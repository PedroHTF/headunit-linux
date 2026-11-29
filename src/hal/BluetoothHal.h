#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

/** Aparelho visto pelo Bluetooth da central. */
struct BtDevice
{
    QString address;      // "AA:BB:CC:DD:EE:FF"
    QString name;
    QString icon;         // "phone", "audio-card", "computer"... (como o BlueZ)
    bool paired = false;
    bool connected = false;
    bool trusted = false;
    bool phone = false;   // oferece viva-voz (HFP) ou é um celular
    int rssi = 0;         // 0 = desconhecido

    QVariantMap toVariant() const;
};

/**
 * Pedido de pareamento em andamento (mostrado num diálogo por cima de tudo).
 * kind:
 *  - "confirm":   os dois mostram o mesmo código; o usuário confirma (Sim/Não).
 *  - "display":   digite [code] no celular (PIN de aparelhos antigos ou passkey).
 *  - "authorize": o celular pediu para parear/conectar sem código; o usuário permite ou não.
 */
struct BtPairingRequest
{
    QString address;
    QString name;
    QString kind;
    QString code;
    bool isEmpty() const { return kind.isEmpty(); }
    QVariantMap toVariant() const;
};

/**
 * Bluetooth da central: ligar/desligar, ficar visível, procurar, parear, conectar e esquecer
 * aparelhos, e responder aos pedidos de pareamento (agente).
 *
 * Implementações:
 *  - SimulatedBluetoothHal: aparelhos de mentira (PC/Windows).
 *  - BluezBluetoothHal (Linux): BlueZ via D-Bus, com agente "DisplayYesNo".
 *
 * O telefone (chamadas, agenda) continua no PhoneHal: depois de pareado e conectado, o
 * oFono enxerga o celular sozinho.
 */
class BluetoothHal : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString name READ name CONSTANT)
    Q_PROPERTY(bool simulated READ isSimulated CONSTANT)
    /** Há um adaptador Bluetooth. */
    Q_PROPERTY(bool available READ isAvailable NOTIFY changed)
    Q_PROPERTY(bool powered READ isPowered NOTIFY changed)
    /** Visível para o celular procurar e parear. */
    Q_PROPERTY(bool discoverable READ isDiscoverable NOTIFY changed)
    /** Procurando aparelhos agora. */
    Q_PROPERTY(bool discovering READ isDiscovering NOTIFY changed)
    /** Nome com que a central aparece no celular. */
    Q_PROPERTY(QString adapterName READ adapterName NOTIFY changed)
    Q_PROPERTY(QVariantList devices READ devicesVariant NOTIFY changed)
    Q_PROPERTY(QVariantMap pairingRequest READ pairingRequestVariant NOTIFY pairingRequestChanged)
    /** Endereço sendo pareado/conectado agora (para mostrar "Pareando..."). */
    Q_PROPERTY(QString busyAddress READ busyAddress NOTIFY changed)
    /** Última mensagem para o usuário ("Pareado com ...", "Falha: ..."). */
    Q_PROPERTY(QString status READ status NOTIFY changed)

public:
    using QObject::QObject;

    virtual QString name() const = 0;
    virtual bool isSimulated() const = 0;

    Q_INVOKABLE virtual void setPowered(bool on) = 0;
    Q_INVOKABLE virtual void setDiscoverable(bool on) = 0;
    Q_INVOKABLE virtual void startDiscovery() = 0;
    Q_INVOKABLE virtual void stopDiscovery() = 0;
    Q_INVOKABLE virtual void pair(const QString &address) = 0;
    Q_INVOKABLE virtual void connectDevice(const QString &address) = 0;
    Q_INVOKABLE virtual void disconnectDevice(const QString &address) = 0;
    /** Esquece o aparelho (desfaz o pareamento). */
    Q_INVOKABLE virtual void removeDevice(const QString &address) = 0;
    /** Resposta ao pedido de pareamento em andamento. */
    Q_INVOKABLE virtual void acceptPairing() = 0;
    Q_INVOKABLE virtual void rejectPairing() = 0;

    bool isAvailable() const { return m_available; }
    bool isPowered() const { return m_powered; }
    bool isDiscoverable() const { return m_discoverable; }
    bool isDiscovering() const { return m_discovering; }
    QString adapterName() const { return m_adapterName; }
    QString busyAddress() const { return m_busy; }
    QString status() const { return m_status; }
    QVector<BtDevice> devices() const { return m_devices; }
    BtPairingRequest pairingRequest() const { return m_request; }

    /** Ordem da lista: conectados, pareados, celulares, sinal mais forte, nome. */
    static QVector<BtDevice> sorted(QVector<BtDevice> devices);
    /** Código de 6 dígitos com zeros à esquerda (passkey do Bluetooth). */
    static QString passkeyText(quint32 passkey);

signals:
    void changed();
    void pairingRequestChanged();
    /** Um aparelho acabou de ser pareado (o app pode, p.ex., atualizar a agenda). */
    void devicePaired(const QString &address, const QString &name);

protected:
    QVariantList devicesVariant() const;
    QVariantMap pairingRequestVariant() const { return m_request.toVariant(); }
    void setRequest(const BtPairingRequest &r);
    void setStatus(const QString &s);
    BtDevice *find(const QString &address);

    bool m_available = false;
    bool m_powered = false;
    bool m_discoverable = false;
    bool m_discovering = false;
    QString m_adapterName;
    QString m_busy;
    QString m_status;
    QVector<BtDevice> m_devices;
    BtPairingRequest m_request;
};
