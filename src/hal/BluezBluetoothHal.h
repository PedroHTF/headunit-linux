#pragma once

#include "hal/BluetoothHal.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVirtualObject>
#include <QHash>
#include <QPointer>

class QDBusServiceWatcher;
class BluezBluetoothHal;

/**
 * Agente de pareamento (org.bluez.Agent1) publicado em /headunit/agent. É um objeto
 * "virtual": trata as mensagens D-Bus na mão (sem QDBusObjectPath em assinaturas de slots,
 * que o Qt 6.4 recusa em alguns casos) e guarda a mensagem para responder depois que o
 * usuário toca Sim/Não.
 */
class BluezAgent : public QDBusVirtualObject
{
    Q_OBJECT
public:
    explicit BluezAgent(BluezBluetoothHal *hal) : m_hal(hal) {}
    QString introspect(const QString &path) const override;
    bool handleMessage(const QDBusMessage &message, const QDBusConnection &connection) override;

private:
    BluezBluetoothHal *m_hal;
};

/**
 * Bluetooth real no Linux pelo BlueZ (D-Bus do sistema, serviço org.bluez).
 *
 * - Adaptador: o primeiro org.bluez.Adapter1 (normalmente /org/bluez/hci0).
 * - Aparelhos: org.bluez.Device1 (ObjectManager + PropertiesChanged).
 * - Agente "DisplayYesNo": confirmação por código (SSP), PIN para aparelhos antigos
 *   (a central gera e mostra o PIN), autorização de pareamento sem código.
 * - Depois de parear: marca como confiável (reconecta sozinho) e conecta (HFP/A2DP/PBAP).
 */
class BluezBluetoothHal : public BluetoothHal
{
    Q_OBJECT
public:
    explicit BluezBluetoothHal(const QDBusConnection &systemBus, QObject *parent = nullptr);
    ~BluezBluetoothHal() override;

    /** org.bluez está no barramento (ou pode ser ativado). */
    static bool serviceAvailable(const QDBusConnection &systemBus);

    QString name() const override { return QStringLiteral("BlueZ"); }
    bool isSimulated() const override { return false; }

    void setPowered(bool on) override;
    void setDiscoverable(bool on) override;
    void startDiscovery() override;
    void stopDiscovery() override;
    void pair(const QString &address) override;
    void connectDevice(const QString &address) override;
    void disconnectDevice(const QString &address) override;
    void removeDevice(const QString &address) override;
    void acceptPairing() override;
    void rejectPairing() override;

    static constexpr const char *kAgentPath = "/headunit/agent";
    /** "/org/bluez/hci0/dev_AA_BB_CC_DD_EE_FF" -> "AA:BB:CC:DD:EE:FF". */
    static QString addressFromPath(const QString &path);
    /** Converte as propriedades de org.bluez.Device1 (UUIDs de HFP/HSP = celular). */
    static BtDevice deviceFromProperties(const QVariantMap &props);

public slots:
    // Sinais do BlueZ (públicos e com QDBusMessage: exigência do QtDBus 6.4).
    void onInterfacesAdded(const QDBusMessage &msg);
    void onInterfacesRemoved(const QDBusMessage &msg);
    void onPropertiesChanged(const QDBusMessage &msg);

private:
    friend class BluezAgent;
    // Chamadas do agente (vindas do BlueZ).
    bool agentRequest(const QDBusMessage &msg, const QString &kind, const QString &code, bool waitForUser);
    void agentCancel();
    bool isPairedPath(const QString &devicePath) const;

    void onServiceUp();
    void onServiceDown();
    void loadObjects();
    void registerAgent();
    void applyObject(const QString &path, const QString &iface, const QVariantMap &props);
    void setAdapterProperty(const QString &name, const QVariant &value);
    /** Chama um método de Device1/Adapter1 e trata o erro com uma mensagem amigável. */
    void callAsync(const QString &path, const QString &iface, const QString &method, const QVariantList &args,
                   int timeoutMs, const std::function<void(const QDBusMessage &)> &onReply);
    QString devicePath(const QString &address) const;
    void publishDevices();
    static QString friendlyError(const QDBusMessage &reply);

    QDBusConnection m_bus;
    QDBusServiceWatcher *m_watcher = nullptr;
    BluezAgent m_agent{this};
    QString m_adapterPath;
    QHash<QString, QVariantMap> m_deviceProps; // caminho -> propriedades do Device1
    QDBusMessage m_pending;                    // pedido do agente esperando o usuário
    bool m_hasPending = false;
};
