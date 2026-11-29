#include "hal/BluetoothHal.h"

#include <algorithm>

QVariantMap BtDevice::toVariant() const
{
    return {{QStringLiteral("address"), address}, {QStringLiteral("name"), name.isEmpty() ? address : name},
            {QStringLiteral("icon"), icon},       {QStringLiteral("paired"), paired},
            {QStringLiteral("connected"), connected}, {QStringLiteral("trusted"), trusted},
            {QStringLiteral("phone"), phone},     {QStringLiteral("rssi"), rssi}};
}

QVariantMap BtPairingRequest::toVariant() const
{
    if (isEmpty()) return {};
    return {{QStringLiteral("address"), address}, {QStringLiteral("name"), name.isEmpty() ? address : name},
            {QStringLiteral("kind"), kind}, {QStringLiteral("code"), code}};
}

QVector<BtDevice> BluetoothHal::sorted(QVector<BtDevice> devices)
{
    std::stable_sort(devices.begin(), devices.end(), [](const BtDevice &a, const BtDevice &b) {
        if (a.connected != b.connected) return a.connected;
        if (a.paired != b.paired) return a.paired;
        if (a.phone != b.phone) return a.phone;
        const int ra = a.rssi ? a.rssi : -1000, rb = b.rssi ? b.rssi : -1000;
        if (ra != rb) return ra > rb;
        return a.name.localeAwareCompare(b.name) < 0;
    });
    return devices;
}

QString BluetoothHal::passkeyText(quint32 passkey)
{
    return QStringLiteral("%1").arg(passkey % 1000000, 6, 10, QLatin1Char('0'));
}

QVariantList BluetoothHal::devicesVariant() const
{
    QVariantList out;
    for (const BtDevice &d : sorted(m_devices)) out << d.toVariant();
    return out;
}

void BluetoothHal::setRequest(const BtPairingRequest &r)
{
    m_request = r;
    emit pairingRequestChanged();
}

void BluetoothHal::setStatus(const QString &s)
{
    m_status = s;
    emit changed();
}

BtDevice *BluetoothHal::find(const QString &address)
{
    for (BtDevice &d : m_devices)
        if (d.address.compare(address, Qt::CaseInsensitive) == 0) return &d;
    return nullptr;
}
