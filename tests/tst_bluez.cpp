// Testa o BluezBluetoothHal contra um BlueZ FALSO publicado num D-Bus de sessão próprio
// (o ctest roda este teste dentro de dbus-run-session). O BlueZ falso chama o agente da
// central de verdade (RequestConfirmation, RequestAuthorization), como o bluetoothd.
#include "hal/BluezBluetoothHal.h"
#include "hal/SimulatedBluetoothHal.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusVariant>
#include <QDBusVirtualObject>
#include <QtTest>

using Ifaces = QMap<QString, QVariantMap>;
using Managed = QMap<QDBusObjectPath, Ifaces>;
Q_DECLARE_METATYPE(Ifaces)
Q_DECLARE_METATYPE(Managed)

namespace {
const QString kAdapterPath = QStringLiteral("/org/bluez/hci0");
const QString kPixel = kAdapterPath + QStringLiteral("/dev_AA_BB_CC_DD_EE_01");
const QString kIphone = kAdapterPath + QStringLiteral("/dev_AA_BB_CC_DD_EE_02");
const QString kHfpAg = QStringLiteral("0000111f-0000-1000-8000-00805f9b34fb");
}

class FakeBluez : public QDBusVirtualObject
{
    Q_OBJECT
public:
    explicit FakeBluez(QDBusConnection bus) : m_bus(bus)
    {
        qDBusRegisterMetaType<Ifaces>();
        qDBusRegisterMetaType<Managed>();
        adapter = {{"Address", "00:11:22:33:44:55"}, {"Alias", "HeadUnit HR-V"}, {"Powered", true},
                   {"Discoverable", false}, {"Discovering", false}, {"Pairable", true}};
        devices[kPixel] = {{"Address", "AA:BB:CC:DD:EE:01"}, {"Name", "Pixel do Pedro"}, {"Alias", "Pixel do Pedro"},
                           {"Icon", "phone"}, {"Paired", true}, {"Trusted", true}, {"Connected", true},
                           {"UUIDs", QStringList{kHfpAg}}};
        QVERIFY(m_bus.registerVirtualObject("/", this, QDBusConnection::SubPath));
        QVERIFY(m_bus.registerService("org.bluez"));
    }
    ~FakeBluez() override
    {
        m_bus.unregisterObject("/");
        m_bus.unregisterService("org.bluez");
    }

    QString introspect(const QString &) const override { return {}; }

    bool handleMessage(const QDBusMessage &msg, const QDBusConnection &) override
    {
        const QString i = msg.interface(), m = msg.member(), path = msg.path();
        calls << m;
        if (m == u"GetManagedObjects") {
            Managed all;
            all[QDBusObjectPath(kAdapterPath)] = {{"org.bluez.Adapter1", adapter}};
            for (auto it = devices.begin(); it != devices.end(); ++it)
                all[QDBusObjectPath(it.key())] = {{"org.bluez.Device1", it.value()}};
            m_bus.send(msg.createReply(QVariant::fromValue(all)));
        } else if (m == u"RegisterAgent") {
            agentService = msg.service();
            agentPath = msg.arguments().value(0).value<QDBusObjectPath>().path();
            capability = msg.arguments().value(1).toString();
            m_bus.send(msg.createReply());
        } else if (i == u"org.freedesktop.DBus.Properties" && m == u"Set") {
            const QString iface = msg.arguments().value(0).toString(), name = msg.arguments().value(1).toString();
            const QVariant v = msg.arguments().value(2).value<QDBusVariant>().variant();
            setProp(path, iface, name, v);
            m_bus.send(msg.createReply());
        } else if (m == u"StartDiscovery") {
            setProp(kAdapterPath, "org.bluez.Adapter1", "Discovering", true);
            addDevice(kIphone, {{"Address", "AA:BB:CC:DD:EE:02"}, {"Name", "iPhone de Ana"}, {"Alias", "iPhone de Ana"},
                                {"Icon", "phone"}, {"Paired", false}, {"Connected", false}, {"RSSI", QVariant::fromValue<short>(-50)}});
            // Aparelho BLE sem nome: a central deve ignorar.
            addDevice(kAdapterPath + "/dev_11_22_33_44_55_66", {{"Address", "11:22:33:44:55:66"}, {"Alias", "11-22-33-44-55-66"}});
            m_bus.send(msg.createReply());
        } else if (m == u"StopDiscovery") {
            setProp(kAdapterPath, "org.bluez.Adapter1", "Discovering", false);
            m_bus.send(msg.createReply());
        } else if (m == u"Pair") {
            // Como o bluetoothd: pede confirmação ao agente e só responde o Pair depois.
            msg.setDelayedReply(true);
            const QDBusMessage pairMsg = msg;
            askAgent("RequestConfirmation", {QVariant::fromValue(QDBusObjectPath(path)), QVariant::fromValue<uint>(42)},
                     [this, pairMsg, path](const QDBusMessage &r) {
                         if (r.type() == QDBusMessage::ErrorMessage) {
                             m_bus.send(pairMsg.createErrorReply("org.bluez.Error.AuthenticationRejected", "recusado"));
                             return;
                         }
                         setProp(path, "org.bluez.Device1", "Paired", true);
                         m_bus.send(pairMsg.createReply());
                     });
        } else if (m == u"Connect") {
            setProp(path, "org.bluez.Device1", "Connected", true);
            m_bus.send(msg.createReply());
        } else if (m == u"Disconnect") {
            setProp(path, "org.bluez.Device1", "Connected", false);
            m_bus.send(msg.createReply());
        } else if (m == u"RemoveDevice") {
            const QString dev = msg.arguments().value(0).value<QDBusObjectPath>().path();
            devices.remove(dev);
            QDBusMessage s = QDBusMessage::createSignal("/", "org.freedesktop.DBus.ObjectManager", "InterfacesRemoved");
            s << QVariant::fromValue(QDBusObjectPath(dev)) << QStringList{"org.bluez.Device1"};
            m_bus.send(s);
            m_bus.send(msg.createReply());
        } else {
            m_bus.send(msg.createReply()); // SetDiscoveryFilter, RequestDefaultAgent, CancelPairing...
        }
        return true;
    }

    void setProp(const QString &path, const QString &iface, const QString &name, const QVariant &v)
    {
        if (path == kAdapterPath) adapter[name] = v;
        else devices[path][name] = v;
        QDBusMessage s = QDBusMessage::createSignal(path, "org.freedesktop.DBus.Properties", "PropertiesChanged");
        s << iface << QVariantMap{{name, v}} << QStringList{};
        m_bus.send(s);
    }

    void addDevice(const QString &path, const QVariantMap &props)
    {
        devices[path] = props;
        QDBusMessage s = QDBusMessage::createSignal("/", "org.freedesktop.DBus.ObjectManager", "InterfacesAdded");
        s << QVariant::fromValue(QDBusObjectPath(path)) << QVariant::fromValue(Ifaces{{"org.bluez.Device1", props}});
        m_bus.send(s);
    }

    /** Chama um método do agente da central e entrega a resposta. */
    void askAgent(const QString &method, const QVariantList &args, std::function<void(const QDBusMessage &)> done)
    {
        QDBusMessage call = QDBusMessage::createMethodCall(agentService, agentPath, "org.bluez.Agent1", method);
        call.setArguments(args);
        auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(call, 60000), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [done, w] {
            lastAgentReply = w->reply();
            done(w->reply());
            w->deleteLater();
        });
    }

    QVariantMap adapter;
    QMap<QString, QVariantMap> devices;
    QString agentService, agentPath, capability;
    QStringList calls;
    static inline QDBusMessage lastAgentReply;

private:
    QDBusConnection m_bus;
};

class TestBluez : public QObject
{
    Q_OBJECT
private:
    QDBusConnection fakeBus() { return QDBusConnection::connectToBus(QDBusConnection::SessionBus, QStringLiteral("fakebluez")); }
    static BtDevice findDev(const BluetoothHal &hal, const QString &address)
    {
        for (const BtDevice &d : hal.devices())
            if (d.address == address) return d;
        return {};
    }

private slots:
    void pureHelpers()
    {
        QCOMPARE(BluezBluetoothHal::addressFromPath(kPixel), QStringLiteral("AA:BB:CC:DD:EE:01"));
        QCOMPARE(BluezBluetoothHal::addressFromPath(kAdapterPath), QString());
        QCOMPARE(BluetoothHal::passkeyText(42), QStringLiteral("000042"));
        const BtDevice d = BluezBluetoothHal::deviceFromProperties(
            {{"Address", "aa:bb:cc:dd:ee:09"}, {"Alias", "Carro"}, {"Icon", "computer"}, {"UUIDs", QStringList{kHfpAg.toUpper()}}});
        QCOMPARE(d.address, QStringLiteral("AA:BB:CC:DD:EE:09"));
        QVERIFY(d.phone); // tem viva-voz (HFP AG), mesmo sem ícone de celular
        QVector<BtDevice> list{{"1", "Zeca", "", false, false, false, false, -40},
                               {"2", "Ana", "", true, false, false, true, 0},
                               {"3", "Bia", "", true, true, false, true, 0},
                               {"4", "Fone", "", false, false, false, false, -90}};
        const auto sorted = BluetoothHal::sorted(list);
        QCOMPARE(sorted[0].name, QStringLiteral("Bia"));  // conectado
        QCOMPARE(sorted[1].name, QStringLiteral("Ana"));  // pareado
        QCOMPARE(sorted[2].name, QStringLiteral("Zeca")); // sinal mais forte
    }

    void simulated()
    {
        SimulatedBluetoothHal bt(nullptr, 0);
        QCOMPARE(bt.devices().size(), 1);
        bt.startDiscovery();
        QCOMPARE(bt.devices().size(), 4);
        QSignalSpy paired(&bt, &BluetoothHal::devicePaired);
        bt.pair(QStringLiteral("AA:BB:CC:DD:EE:02"));
        QCOMPARE(bt.pairingRequest().kind, QStringLiteral("confirm"));
        QCOMPARE(bt.pairingRequest().code.size(), 6);
        bt.acceptPairing();
        QVERIFY(bt.pairingRequest().isEmpty());
        QCOMPARE(paired.count(), 1);
        QVERIFY(findDev(bt, "AA:BB:CC:DD:EE:02").connected);
        bt.removeDevice(QStringLiteral("AA:BB:CC:DD:EE:02"));
        QVERIFY(findDev(bt, "AA:BB:CC:DD:EE:02").address.isEmpty());
    }

    void bluezFlow()
    {
        if (!QDBusConnection::sessionBus().isConnected()) QSKIP("Sem D-Bus de sessão (rode com dbus-run-session)");
        QDBusConnection bus = fakeBus();
        FakeBluez fake(bus);
        QVERIFY(BluezBluetoothHal::serviceAvailable(QDBusConnection::sessionBus()));

        BluezBluetoothHal bt(QDBusConnection::sessionBus());
        QTRY_VERIFY(bt.isAvailable());
        QVERIFY(bt.isPowered());
        QCOMPARE(bt.adapterName(), QStringLiteral("HeadUnit HR-V"));
        QTRY_COMPARE(fake.capability, QStringLiteral("DisplayYesNo"));
        QVERIFY(findDev(bt, "AA:BB:CC:DD:EE:01").connected);

        // Ficar visível: tempo limite, pareável e visível.
        bt.setDiscoverable(true);
        QTRY_VERIFY(bt.isDiscoverable());
        QCOMPARE(fake.adapter.value("DiscoverableTimeout").toUInt(), 180u);

        // Busca: aparece o iPhone; o aparelho BLE sem nome fica de fora.
        bt.startDiscovery();
        QTRY_VERIFY(!findDev(bt, "AA:BB:CC:DD:EE:02").address.isEmpty());
        QVERIFY(bt.isDiscovering());
        QVERIFY(findDev(bt, "11:22:33:44:55:66").address.isEmpty());
        QCOMPARE(bt.devices().size(), 2);

        // Pareamento iniciado pela central: código de confirmação -> Parear -> confiável e conectado.
        QSignalSpy paired(&bt, &BluetoothHal::devicePaired);
        bt.pair(QStringLiteral("AA:BB:CC:DD:EE:02"));
        QTRY_COMPARE(bt.pairingRequest().kind, QStringLiteral("confirm"));
        QCOMPARE(bt.pairingRequest().code, QStringLiteral("000042"));
        QCOMPARE(bt.pairingRequest().name, QStringLiteral("iPhone de Ana"));
        QCOMPARE(bt.busyAddress(), QStringLiteral("AA:BB:CC:DD:EE:02"));
        bt.acceptPairing();
        QTRY_VERIFY(findDev(bt, "AA:BB:CC:DD:EE:02").connected);
        QVERIFY(findDev(bt, "AA:BB:CC:DD:EE:02").paired);
        QTRY_VERIFY(fake.devices[kIphone].value("Trusted").toBool());
        QCOMPARE(paired.count(), 1);
        QVERIFY(!fake.calls.contains("StartDiscovery") || fake.calls.contains("StopDiscovery"));

        // Pedido vindo do celular, sem código: a central recusa.
        fake.askAgent("RequestAuthorization", {QVariant::fromValue(QDBusObjectPath(kPixel))}, [](const QDBusMessage &) {});
        QTRY_COMPARE(bt.pairingRequest().kind, QStringLiteral("authorize"));
        bt.rejectPairing();
        QTRY_COMPARE(FakeBluez::lastAgentReply.errorName(), QStringLiteral("org.bluez.Error.Rejected"));
        QVERIFY(bt.pairingRequest().isEmpty());

        // Serviço de aparelho já pareado: aceito direto, sem perguntar.
        FakeBluez::lastAgentReply = {};
        fake.askAgent("AuthorizeService", {QVariant::fromValue(QDBusObjectPath(kPixel)), kHfpAg}, [](const QDBusMessage &) {});
        QTRY_COMPARE(FakeBluez::lastAgentReply.type(), QDBusMessage::ReplyMessage);
        QVERIFY(bt.pairingRequest().isEmpty());

        // PIN de aparelho antigo: a central gera e mostra.
        fake.askAgent("RequestPinCode", {QVariant::fromValue(QDBusObjectPath(kPixel))}, [](const QDBusMessage &) {});
        QTRY_COMPARE(bt.pairingRequest().kind, QStringLiteral("display"));
        QTRY_COMPARE(FakeBluez::lastAgentReply.arguments().value(0).toString(), bt.pairingRequest().code);
        bt.acceptPairing();

        // Esquecer.
        bt.removeDevice(QStringLiteral("AA:BB:CC:DD:EE:02"));
        QTRY_VERIFY(findDev(bt, "AA:BB:CC:DD:EE:02").address.isEmpty());
    }

    void cleanup() { QDBusConnection::disconnectFromBus(QStringLiteral("fakebluez")); }
};

QTEST_GUILESS_MAIN(TestBluez)
#include "tst_bluez.moc"
