#include "hal/SimulatedBluetoothHal.h"

#include <QRandomGenerator>

#include <algorithm>

SimulatedBluetoothHal::SimulatedBluetoothHal(QObject *parent, int delayMs) : BluetoothHal(parent), m_delay(delayMs)
{
    m_available = true;
    m_powered = true;
    m_adapterName = QStringLiteral("HeadUnit HR-V");
    m_devices = {{QStringLiteral("AA:BB:CC:DD:EE:01"), QStringLiteral("Pixel do Pedro"), QStringLiteral("phone"),
                  true, true, true, true, 0}};
}

void SimulatedBluetoothHal::later(const std::function<void()> &f)
{
    if (m_delay <= 0) f();
    else QTimer::singleShot(m_delay, this, f);
}

void SimulatedBluetoothHal::setPowered(bool on)
{
    if (on == m_powered) return;
    m_powered = on;
    if (!on) {
        m_discoverable = m_discovering = false;
        for (BtDevice &d : m_devices) d.connected = false;
    }
    emit changed();
}

void SimulatedBluetoothHal::setDiscoverable(bool on)
{
    if (!m_powered && on) setPowered(true);
    m_discoverable = on;
    setStatus(on ? QStringLiteral("Visível como \"%1\". Procure no celular.").arg(m_adapterName) : QString());
}

void SimulatedBluetoothHal::startDiscovery()
{
    if (!m_powered) setPowered(true);
    m_discovering = true;
    emit changed();
    later([this] {
        if (!m_discovering) return;
        auto add = [this](const QString &addr, const QString &name, const QString &icon, bool phone, int rssi) {
            if (!find(addr)) m_devices.append({addr, name, icon, false, false, false, phone, rssi});
        };
        add(QStringLiteral("AA:BB:CC:DD:EE:02"), QStringLiteral("iPhone de Ana"), QStringLiteral("phone"), true, -52);
        add(QStringLiteral("AA:BB:CC:DD:EE:03"), QStringLiteral("Galaxy S23"), QStringLiteral("phone"), true, -70);
        add(QStringLiteral("AA:BB:CC:DD:EE:04"), QStringLiteral("Fone JBL"), QStringLiteral("audio-headphones"), false, -80);
        emit changed();
    });
}

void SimulatedBluetoothHal::stopDiscovery()
{
    m_discovering = false;
    emit changed();
}

void SimulatedBluetoothHal::pair(const QString &address)
{
    BtDevice *d = find(address);
    if (!d || d->paired) return;
    m_discovering = false;
    m_busy = d->address;
    setStatus(QStringLiteral("Pareando com %1...").arg(d->name));
    const quint32 code = QRandomGenerator::global()->bounded(1000000u);
    later([this, a = d->address, n = d->name, code] {
        setRequest({a, n, QStringLiteral("confirm"), passkeyText(code)});
    });
}

void SimulatedBluetoothHal::acceptPairing()
{
    const BtPairingRequest r = m_request;
    if (r.isEmpty()) return;
    setRequest({});
    BtDevice *d = find(r.address);
    if (!d) {
        m_devices.append({r.address, r.name, QStringLiteral("phone"), false, false, false, true, -60});
        d = &m_devices.last();
    }
    d->paired = d->trusted = d->connected = true;
    m_busy.clear();
    setStatus(QStringLiteral("Pareado e conectado: %1").arg(d->name));
    emit devicePaired(d->address, d->name);
}

void SimulatedBluetoothHal::rejectPairing()
{
    if (m_request.isEmpty()) return;
    setRequest({});
    m_busy.clear();
    setStatus(QStringLiteral("Pareamento recusado."));
}

void SimulatedBluetoothHal::connectDevice(const QString &address)
{
    BtDevice *d = find(address);
    if (!d || !d->paired) return;
    m_busy = d->address;
    emit changed();
    later([this, a = d->address] {
        if (BtDevice *x = find(a)) x->connected = true;
        m_busy.clear();
        emit changed();
    });
}

void SimulatedBluetoothHal::disconnectDevice(const QString &address)
{
    if (BtDevice *d = find(address)) d->connected = false;
    emit changed();
}

void SimulatedBluetoothHal::removeDevice(const QString &address)
{
    m_devices.erase(std::remove_if(m_devices.begin(), m_devices.end(),
                                   [&](const BtDevice &d) { return d.address == address; }),
                    m_devices.end());
    setStatus(QStringLiteral("Aparelho esquecido."));
}

void SimulatedBluetoothHal::simulateIncomingPairing()
{
    if (!m_discoverable) setDiscoverable(true);
    setRequest({QStringLiteral("AA:BB:CC:DD:EE:05"), QStringLiteral("Moto G (visitante)"), QStringLiteral("confirm"),
                passkeyText(QRandomGenerator::global()->bounded(1000000u))});
}
