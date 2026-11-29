#pragma once

#include "hal/BluetoothHal.h"

#include <QTimer>
#include <functional>

/**
 * Bluetooth de mentira: um celular já pareado, outros que aparecem na busca, pareamento com
 * código de confirmação. O simulador pode fazer um celular pedir pareamento.
 */
class SimulatedBluetoothHal : public BluetoothHal
{
    Q_OBJECT
public:
    /** @param delayMs tempo das "operações" (busca, pareamento); 0 nos testes. */
    explicit SimulatedBluetoothHal(QObject *parent = nullptr, int delayMs = 1200);

    QString name() const override { return QStringLiteral("Bluetooth simulado"); }
    bool isSimulated() const override { return true; }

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

    /** Simulador: um celular procura a central e pede pareamento (precisa estar visível). */
    Q_INVOKABLE void simulateIncomingPairing();

private:
    void later(const std::function<void()> &f);
    int m_delay;
};
