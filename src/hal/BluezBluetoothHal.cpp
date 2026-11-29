#include "hal/BluezBluetoothHal.h"

#include <QDBusArgument>
#include <QDBusConnectionInterface>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusReply>
#include <QDBusServiceWatcher>
#include <QDBusVariant>
#include <QRandomGenerator>
#include <QTimer>

namespace {
const QString kService = QStringLiteral("org.bluez");
const QString kAdapter = QStringLiteral("org.bluez.Adapter1");
const QString kDevice = QStringLiteral("org.bluez.Device1");
const QString kAgentManager = QStringLiteral("org.bluez.AgentManager1");
const QString kAgent = QStringLiteral("org.bluez.Agent1");
const QString kProps = QStringLiteral("org.freedesktop.DBus.Properties");
const QString kObjectManager = QStringLiteral("org.freedesktop.DBus.ObjectManager");
constexpr int kDiscoverableSeconds = 180;
constexpr int kDiscoveryMs = 30000;

using Interfaces = QMap<QString, QVariantMap>;

/** a{sa{sv}}: interface -> propriedades. */
Interfaces readInterfaces(const QDBusArgument &arg)
{
    Interfaces out;
    arg.beginMap();
    while (!arg.atEnd()) {
        QString name;
        QVariantMap props;
        arg.beginMapEntry();
        arg >> name >> props;
        arg.endMapEntry();
        out.insert(name, props);
    }
    arg.endMap();
    return out;
}

QString pathArg(const QDBusMessage &m, int i = 0) { return m.arguments().value(i).value<QDBusObjectPath>().path(); }
} // namespace

// ---- Agente --------------------------------------------------------------------------------

QString BluezAgent::introspect(const QString &) const
{
    return QStringLiteral(
        "<interface name=\"org.bluez.Agent1\">"
        "<method name=\"Release\"/>"
        "<method name=\"RequestPinCode\"><arg type=\"o\" direction=\"in\"/><arg type=\"s\" direction=\"out\"/></method>"
        "<method name=\"DisplayPinCode\"><arg type=\"o\" direction=\"in\"/><arg type=\"s\" direction=\"in\"/></method>"
        "<method name=\"RequestPasskey\"><arg type=\"o\" direction=\"in\"/><arg type=\"u\" direction=\"out\"/></method>"
        "<method name=\"DisplayPasskey\"><arg type=\"o\" direction=\"in\"/><arg type=\"u\" direction=\"in\"/><arg type=\"q\" direction=\"in\"/></method>"
        "<method name=\"RequestConfirmation\"><arg type=\"o\" direction=\"in\"/><arg type=\"u\" direction=\"in\"/></method>"
        "<method name=\"RequestAuthorization\"><arg type=\"o\" direction=\"in\"/></method>"
        "<method name=\"AuthorizeService\"><arg type=\"o\" direction=\"in\"/><arg type=\"s\" direction=\"in\"/></method>"
        "<method name=\"Cancel\"/>"
        "</interface>");
}

bool BluezAgent::handleMessage(const QDBusMessage &msg, const QDBusConnection &bus)
{
    if (msg.type() != QDBusMessage::MethodCallMessage || (!msg.interface().isEmpty() && msg.interface() != kAgent))
        return false;
    const QString m = msg.member();
    if (m == u"Release") {
        bus.send(msg.createReply());
    } else if (m == u"Cancel") {
        m_hal->agentCancel();
        bus.send(msg.createReply());
    } else if (m == u"RequestPinCode") {
        // Aparelho antigo (sem SSP): a central inventa o PIN e mostra; o usuário digita no celular.
        const QString pin = QStringLiteral("%1").arg(QRandomGenerator::global()->bounded(10000), 4, 10, QLatin1Char('0'));
        m_hal->agentRequest(msg, QStringLiteral("display"), pin, false);
        bus.send(msg.createReply(pin));
    } else if (m == u"DisplayPinCode") {
        m_hal->agentRequest(msg, QStringLiteral("display"), msg.arguments().value(1).toString(), false);
        bus.send(msg.createReply());
    } else if (m == u"DisplayPasskey") {
        m_hal->agentRequest(msg, QStringLiteral("display"), BluetoothHal::passkeyText(msg.arguments().value(1).toUInt()), false);
        bus.send(msg.createReply());
    } else if (m == u"RequestPasskey") {
        // Capacidade "DisplayYesNo": a central não tem como digitar um código.
        bus.send(msg.createErrorReply(QStringLiteral("org.bluez.Error.Rejected"), QStringLiteral("Sem teclado")));
    } else if (m == u"RequestConfirmation") {
        m_hal->agentRequest(msg, QStringLiteral("confirm"), BluetoothHal::passkeyText(msg.arguments().value(1).toUInt()), true);
    } else if (m == u"RequestAuthorization") {
        m_hal->agentRequest(msg, QStringLiteral("authorize"), QString(), true);
    } else if (m == u"AuthorizeService") {
        // Serviços (viva-voz, agenda, música) de aparelhos já pareados: aceita direto.
        if (m_hal->isPairedPath(pathArg(msg))) bus.send(msg.createReply());
        else m_hal->agentRequest(msg, QStringLiteral("authorize"), QString(), true);
    } else {
        bus.send(msg.createErrorReply(QStringLiteral("org.freedesktop.DBus.Error.UnknownMethod"), m));
    }
    return true;
}

// ---- HAL -----------------------------------------------------------------------------------

BluezBluetoothHal::BluezBluetoothHal(const QDBusConnection &systemBus, QObject *parent)
    : BluetoothHal(parent), m_bus(systemBus)
{
    m_bus.registerVirtualObject(QString::fromLatin1(kAgentPath), &m_agent, QDBusConnection::SingleNode);
    m_watcher = new QDBusServiceWatcher(kService, m_bus,
                                        QDBusServiceWatcher::WatchForRegistration | QDBusServiceWatcher::WatchForUnregistration, this);
    connect(m_watcher, &QDBusServiceWatcher::serviceRegistered, this, &BluezBluetoothHal::onServiceUp);
    connect(m_watcher, &QDBusServiceWatcher::serviceUnregistered, this, &BluezBluetoothHal::onServiceDown);

    const QString any; // caminho vazio = qualquer objeto do serviço
    m_bus.connect(kService, QStringLiteral("/"), kObjectManager, QStringLiteral("InterfacesAdded"), this, SLOT(onInterfacesAdded(QDBusMessage)));
    m_bus.connect(kService, QStringLiteral("/"), kObjectManager, QStringLiteral("InterfacesRemoved"), this, SLOT(onInterfacesRemoved(QDBusMessage)));
    m_bus.connect(kService, any, kProps, QStringLiteral("PropertiesChanged"), this, SLOT(onPropertiesChanged(QDBusMessage)));
    onServiceUp();
}

BluezBluetoothHal::~BluezBluetoothHal()
{
    if (m_hasPending) m_bus.send(m_pending.createErrorReply(QStringLiteral("org.bluez.Error.Canceled"), QString()));
    m_bus.unregisterObject(QString::fromLatin1(kAgentPath));
}

bool BluezBluetoothHal::serviceAvailable(const QDBusConnection &systemBus)
{
    if (!systemBus.isConnected() || !systemBus.interface()) return false;
    if (systemBus.interface()->isServiceRegistered(kService).value()) return true;
    const QDBusReply<QStringList> activatable = systemBus.interface()->call(QStringLiteral("ListActivatableNames"));
    return activatable.isValid() && activatable.value().contains(kService);
}

QString BluezBluetoothHal::addressFromPath(const QString &path)
{
    const int i = path.lastIndexOf(QStringLiteral("/dev_"));
    if (i < 0) return {};
    QString a = path.mid(i + 5);
    if (a.size() != 17) return {};
    return a.replace(QLatin1Char('_'), QLatin1Char(':')).toUpper();
}

BtDevice BluezBluetoothHal::deviceFromProperties(const QVariantMap &p)
{
    BtDevice d;
    d.address = p.value(QStringLiteral("Address")).toString().toUpper();
    d.name = p.value(QStringLiteral("Alias"), p.value(QStringLiteral("Name"))).toString();
    d.icon = p.value(QStringLiteral("Icon")).toString();
    d.paired = p.value(QStringLiteral("Paired")).toBool();
    d.connected = p.value(QStringLiteral("Connected")).toBool();
    d.trusted = p.value(QStringLiteral("Trusted")).toBool();
    d.rssi = p.value(QStringLiteral("RSSI")).toInt();
    const QStringList uuids = p.value(QStringLiteral("UUIDs")).toStringList();
    // 0x111F = viva-voz (HFP, lado do celular); 0x1112 = fone (HSP, lado do celular).
    d.phone = d.icon == u"phone" || uuids.contains(QStringLiteral("0000111f-0000-1000-8000-00805f9b34fb"), Qt::CaseInsensitive)
              || uuids.contains(QStringLiteral("00001112-0000-1000-8000-00805f9b34fb"), Qt::CaseInsensitive);
    return d;
}

void BluezBluetoothHal::onServiceUp()
{
    loadObjects();
    registerAgent();
}

void BluezBluetoothHal::onServiceDown()
{
    m_available = m_powered = m_discoverable = m_discovering = false;
    m_adapterPath.clear();
    m_deviceProps.clear();
    m_devices.clear();
    agentCancel();
    emit changed();
}

void BluezBluetoothHal::registerAgent()
{
    const QVariant agent = QVariant::fromValue(QDBusObjectPath(QString::fromLatin1(kAgentPath)));
    callAsync(QStringLiteral("/org/bluez"), kAgentManager, QStringLiteral("RegisterAgent"),
              {agent, QStringLiteral("DisplayYesNo")}, 5000, [this, agent](const QDBusMessage &r) {
                  if (r.type() == QDBusMessage::ErrorMessage
                      && r.errorName() != u"org.bluez.Error.AlreadyExists") {
                      qWarning().noquote() << "Bluetooth: agente não registrado:" << r.errorMessage();
                      return;
                  }
                  callAsync(QStringLiteral("/org/bluez"), kAgentManager, QStringLiteral("RequestDefaultAgent"), {agent}, 5000,
                            [](const QDBusMessage &) {});
              });
}

void BluezBluetoothHal::loadObjects()
{
    callAsync(QStringLiteral("/"), kObjectManager, QStringLiteral("GetManagedObjects"), {}, 10000, [this](const QDBusMessage &r) {
        if (r.type() == QDBusMessage::ErrorMessage) {
            setStatus(QStringLiteral("BlueZ não respondeu: %1").arg(r.errorMessage()));
            return;
        }
        const QDBusArgument arg = r.arguments().value(0).value<QDBusArgument>();
        arg.beginMap();
        while (!arg.atEnd()) {
            QDBusObjectPath path;
            arg.beginMapEntry();
            arg >> path;
            const Interfaces ifaces = readInterfaces(arg);
            arg.endMapEntry();
            for (auto it = ifaces.begin(); it != ifaces.end(); ++it) applyObject(path.path(), it.key(), it.value());
        }
        arg.endMap();
        publishDevices();
    });
}

void BluezBluetoothHal::applyObject(const QString &path, const QString &iface, const QVariantMap &props)
{
    if (iface == kAdapter) {
        if (m_adapterPath.isEmpty()) m_adapterPath = path;
        if (path != m_adapterPath) return;
        m_available = true;
        auto get = [&](const char *k, auto &field) {
            const QString key = QString::fromLatin1(k);
            if (props.contains(key)) field = qvariant_cast<std::decay_t<decltype(field)>>(props.value(key));
        };
        get("Powered", m_powered);
        get("Discoverable", m_discoverable);
        get("Discovering", m_discovering);
        get("Alias", m_adapterName);
    } else if (iface == kDevice) {
        QVariantMap &stored = m_deviceProps[path];
        const bool wasPaired = stored.value(QStringLiteral("Paired")).toBool();
        for (auto it = props.begin(); it != props.end(); ++it) stored.insert(it.key(), it.value());
        const BtDevice d = deviceFromProperties(stored);
        if (!wasPaired && d.paired) {
            // Pareado (por nós ou pelo celular): confiável = reconecta sozinho nas próximas viagens.
            if (!d.trusted)
                callAsync(path, kProps, QStringLiteral("Set"),
                          {kDevice, QStringLiteral("Trusted"), QVariant::fromValue(QDBusVariant(true))}, 5000,
                          [](const QDBusMessage &) {});
            if (m_request.address == d.address && m_request.kind == u"display") setRequest({});
            setStatus(QStringLiteral("Pareado: %1").arg(d.name));
            emit devicePaired(d.address, d.name);
        }
    }
}

void BluezBluetoothHal::publishDevices()
{
    m_devices.clear();
    const QString prefix = m_adapterPath + QLatin1Char('/');
    for (auto it = m_deviceProps.cbegin(); it != m_deviceProps.cend(); ++it) {
        if (!m_adapterPath.isEmpty() && !it.key().startsWith(prefix)) continue;
        const BtDevice d = deviceFromProperties(it.value());
        // Sem nome e não pareado: quase sempre ruído de BLE (relógios, sensores, etc.).
        if (!d.paired && !it.value().contains(QStringLiteral("Name"))) continue;
        m_devices.append(d);
    }
    emit changed();
}

void BluezBluetoothHal::onInterfacesAdded(const QDBusMessage &msg)
{
    const QString path = pathArg(msg);
    const Interfaces ifaces = readInterfaces(msg.arguments().value(1).value<QDBusArgument>());
    for (auto it = ifaces.begin(); it != ifaces.end(); ++it) applyObject(path, it.key(), it.value());
    publishDevices();
}

void BluezBluetoothHal::onInterfacesRemoved(const QDBusMessage &msg)
{
    const QString path = pathArg(msg);
    const QStringList ifaces = msg.arguments().value(1).toStringList();
    if (ifaces.contains(kDevice)) m_deviceProps.remove(path);
    if (ifaces.contains(kAdapter) && path == m_adapterPath) {
        onServiceDown();
        return;
    }
    publishDevices();
}

void BluezBluetoothHal::onPropertiesChanged(const QDBusMessage &msg)
{
    const QString iface = msg.arguments().value(0).toString();
    if (iface != kAdapter && iface != kDevice) return;
    QVariantMap changedProps = qdbus_cast<QVariantMap>(msg.arguments().value(1));
    applyObject(msg.path(), iface, changedProps);
    publishDevices();
}

// ---- Comandos -------------------------------------------------------------------------------

void BluezBluetoothHal::callAsync(const QString &path, const QString &iface, const QString &method, const QVariantList &args,
                                  int timeoutMs, const std::function<void(const QDBusMessage &)> &onReply)
{
    QDBusMessage call = QDBusMessage::createMethodCall(kService, path, iface, method);
    call.setArguments(args);
    auto *watcher = new QDBusPendingCallWatcher(m_bus.asyncCall(call, timeoutMs), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [onReply](QDBusPendingCallWatcher *w) {
        onReply(w->reply());
        w->deleteLater();
    });
}

void BluezBluetoothHal::setAdapterProperty(const QString &name, const QVariant &value)
{
    if (m_adapterPath.isEmpty()) {
        setStatus(QStringLiteral("Nenhum adaptador Bluetooth encontrado."));
        return;
    }
    callAsync(m_adapterPath, kProps, QStringLiteral("Set"), {kAdapter, name, QVariant::fromValue(QDBusVariant(value))}, 5000,
              [this, name](const QDBusMessage &r) {
                  if (r.type() == QDBusMessage::ErrorMessage) setStatus(QStringLiteral("Bluetooth: %1").arg(friendlyError(r)));
              });
}

QString BluezBluetoothHal::devicePath(const QString &address) const
{
    if (m_adapterPath.isEmpty()) return {};
    return m_adapterPath + QStringLiteral("/dev_") + QString(address).toUpper().replace(QLatin1Char(':'), QLatin1Char('_'));
}

QString BluezBluetoothHal::friendlyError(const QDBusMessage &reply)
{
    const QString e = reply.errorName();
    if (e.endsWith(u"AuthenticationFailed")) return QStringLiteral("falha na autenticação (os códigos eram iguais?)");
    if (e.endsWith(u"AuthenticationCanceled") || e.endsWith(u"AuthenticationRejected") || e.endsWith(u"Canceled"))
        return QStringLiteral("pareamento cancelado");
    if (e.endsWith(u"AuthenticationTimeout") || e.endsWith(u"ConnectionAttemptFailed") || e.endsWith(u"PageTimeout")
        || e.contains(u"NoReply"))
        return QStringLiteral("o aparelho não respondeu (está perto e com o Bluetooth ligado?)");
    if (e.endsWith(u"AlreadyExists")) return QStringLiteral("já está pareado");
    if (e.endsWith(u"InProgress")) return QStringLiteral("já está em andamento");
    if (e.endsWith(u"NotReady")) return QStringLiteral("Bluetooth desligado");
    return reply.errorMessage().isEmpty() ? e : reply.errorMessage();
}

void BluezBluetoothHal::setPowered(bool on)
{
    setAdapterProperty(QStringLiteral("Powered"), on);
}

void BluezBluetoothHal::setDiscoverable(bool on)
{
    if (on) {
        if (!m_powered) setPowered(true);
        setAdapterProperty(QStringLiteral("DiscoverableTimeout"), QVariant::fromValue<uint>(kDiscoverableSeconds));
        setAdapterProperty(QStringLiteral("Pairable"), true);
        setStatus(QStringLiteral("Visível como \"%1\" por %2 min. Procure no celular.").arg(m_adapterName).arg(kDiscoverableSeconds / 60));
    } else {
        setStatus(QString());
    }
    setAdapterProperty(QStringLiteral("Discoverable"), on);
}

void BluezBluetoothHal::startDiscovery()
{
    if (m_adapterPath.isEmpty()) return;
    if (!m_powered) setPowered(true);
    // Só Bluetooth clássico: celulares e fones; evita a enxurrada de aparelhos BLE.
    const QVariantMap filter{{QStringLiteral("Transport"), QStringLiteral("bredr")}};
    callAsync(m_adapterPath, kAdapter, QStringLiteral("SetDiscoveryFilter"), {filter}, 5000, [this](const QDBusMessage &) {
        callAsync(m_adapterPath, kAdapter, QStringLiteral("StartDiscovery"), {}, 5000, [this](const QDBusMessage &r) {
            if (r.type() == QDBusMessage::ErrorMessage && !r.errorName().endsWith(u"InProgress"))
                setStatus(QStringLiteral("Não foi possível procurar: %1").arg(friendlyError(r)));
        });
    });
    QTimer::singleShot(kDiscoveryMs, this, [this] { if (m_discovering) stopDiscovery(); });
}

void BluezBluetoothHal::stopDiscovery()
{
    if (m_adapterPath.isEmpty()) return;
    callAsync(m_adapterPath, kAdapter, QStringLiteral("StopDiscovery"), {}, 5000, [](const QDBusMessage &) {});
}

void BluezBluetoothHal::pair(const QString &address)
{
    const QString path = devicePath(address);
    if (path.isEmpty() || !m_deviceProps.contains(path)) return;
    if (m_discovering) stopDiscovery(); // a busca atrapalha o pareamento em vários adaptadores
    m_busy = address.toUpper();
    const QString name = deviceFromProperties(m_deviceProps.value(path)).name;
    setStatus(QStringLiteral("Pareando com %1...").arg(name));
    callAsync(path, kDevice, QStringLiteral("Pair"), {}, 90000, [this, path, name](const QDBusMessage &r) {
        m_busy.clear();
        if (m_request.kind == u"display") setRequest({});
        if (r.type() == QDBusMessage::ErrorMessage && !r.errorName().endsWith(u"AlreadyExists")) {
            setStatus(QStringLiteral("Não pareou com %1: %2").arg(name, friendlyError(r)));
            return;
        }
        setStatus(QStringLiteral("Pareado com %1. Conectando...").arg(name));
        connectDevice(addressFromPath(path));
    });
}

void BluezBluetoothHal::connectDevice(const QString &address)
{
    const QString path = devicePath(address);
    if (path.isEmpty()) return;
    m_busy = address.toUpper();
    emit changed();
    callAsync(path, kDevice, QStringLiteral("Connect"), {}, 30000, [this, path](const QDBusMessage &r) {
        m_busy.clear();
        const QString name = deviceFromProperties(m_deviceProps.value(path)).name;
        if (r.type() == QDBusMessage::ErrorMessage) setStatus(QStringLiteral("Não conectou %1: %2").arg(name, friendlyError(r)));
        else setStatus(QStringLiteral("Conectado: %1").arg(name));
    });
}

void BluezBluetoothHal::disconnectDevice(const QString &address)
{
    const QString path = devicePath(address);
    if (path.isEmpty()) return;
    callAsync(path, kDevice, QStringLiteral("Disconnect"), {}, 10000, [](const QDBusMessage &) {});
}

void BluezBluetoothHal::removeDevice(const QString &address)
{
    const QString path = devicePath(address);
    if (path.isEmpty()) return;
    callAsync(m_adapterPath, kAdapter, QStringLiteral("RemoveDevice"), {QVariant::fromValue(QDBusObjectPath(path))}, 10000,
              [this](const QDBusMessage &r) {
                  setStatus(r.type() == QDBusMessage::ErrorMessage ? QStringLiteral("Não foi possível esquecer: %1").arg(friendlyError(r))
                                                                   : QStringLiteral("Aparelho esquecido."));
              });
}

// ---- Pedidos do agente ----------------------------------------------------------------------

bool BluezBluetoothHal::isPairedPath(const QString &devicePath) const
{
    return m_deviceProps.value(devicePath).value(QStringLiteral("Paired")).toBool();
}

bool BluezBluetoothHal::agentRequest(const QDBusMessage &msg, const QString &kind, const QString &code, bool waitForUser)
{
    if (m_hasPending) { // um pedido novo substitui o anterior
        m_bus.send(m_pending.createErrorReply(QStringLiteral("org.bluez.Error.Canceled"), QString()));
        m_hasPending = false;
    }
    const QString path = pathArg(msg);
    if (waitForUser) {
        msg.setDelayedReply(true);
        m_pending = msg;
        m_hasPending = true;
    }
    BtDevice d = deviceFromProperties(m_deviceProps.value(path));
    if (d.address.isEmpty()) d.address = addressFromPath(path);
    setRequest({d.address, d.name, kind, code});
    return true;
}

void BluezBluetoothHal::agentCancel()
{
    m_hasPending = false;
    if (!m_request.isEmpty()) {
        setRequest({});
        setStatus(QStringLiteral("Pareamento cancelado pelo aparelho."));
    }
}

void BluezBluetoothHal::acceptPairing()
{
    if (m_hasPending) m_bus.send(m_pending.createReply());
    m_hasPending = false;
    setRequest({});
}

void BluezBluetoothHal::rejectPairing()
{
    if (m_hasPending)
        m_bus.send(m_pending.createErrorReply(QStringLiteral("org.bluez.Error.Rejected"), QStringLiteral("Recusado na central")));
    m_hasPending = false;
    if (!m_busy.isEmpty())
        callAsync(devicePath(m_busy), kDevice, QStringLiteral("CancelPairing"), {}, 5000, [](const QDBusMessage &) {});
    setRequest({});
}
