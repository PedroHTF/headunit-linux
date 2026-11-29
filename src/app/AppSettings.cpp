#include "app/AppSettings.h"

#include <QRegularExpression>
#include <QTime>
#include <QtMath>
#include <algorithm>

AppSettings::AppSettings(QSettings *storage, QObject *parent)
    : QObject(parent), m_default(QStringLiteral("HeadUnit"), QStringLiteral("HeadUnit"))
{
    m_storage = storage ? storage : &m_default;
    m_videoWhileDriving = m_storage->value(QStringLiteral("video/whileDriving"), false).toBool();
    m_themeMode = m_storage->value(QStringLiteral("theme/mode"), m_themeMode).toString();
    m_highContrast = m_storage->value(QStringLiteral("theme/highContrast"), false).toBool();
    const QString res = normalizeResolution(m_storage->value(QStringLiteral("screen/resolution")).toString());
    if (!res.isEmpty()) m_resolution = res;
    m_uiScale = std::clamp(m_storage->value(QStringLiteral("screen/uiScale"), 1.0).toDouble(), 0.6, 2.0);
    m_textScale = std::clamp(m_storage->value(QStringLiteral("screen/textScale"), 1.0).toDouble(), 0.7, 1.6);
    m_marginH = std::clamp(m_storage->value(QStringLiteral("screen/marginH"), 0).toInt(), 0, 120);
    m_marginV = std::clamp(m_storage->value(QStringLiteral("screen/marginV"), 0).toInt(), 0, 120);
    m_navOnRight = m_storage->value(QStringLiteral("screen/navOnRight"), false).toBool();

    m_clock.setInterval(60 * 1000);
    connect(&m_clock, &QTimer::timeout, this, [this] {
        if (m_themeMode == u"auto") emit changed();
    });
    m_clock.start();
}

void AppSettings::setVideoWhileDriving(bool v)
{
    if (v == m_videoWhileDriving) return;
    m_videoWhileDriving = v;
    save(QStringLiteral("video/whileDriving"), v);
    emit changed();
}

void AppSettings::setThemeMode(const QString &mode)
{
    const QString m = (mode == u"light" || mode == u"dark") ? mode : QStringLiteral("auto");
    if (m == m_themeMode) return;
    m_themeMode = m;
    save(QStringLiteral("theme/mode"), m);
    emit changed();
}

void AppSettings::setHighContrast(bool v)
{
    if (v == m_highContrast) return;
    m_highContrast = v;
    save(QStringLiteral("theme/highContrast"), v);
    emit changed();
}

bool AppSettings::dark() const
{
    if (m_themeMode == u"dark") return true;
    if (m_themeMode == u"light") return false;
    return isNight(QTime::currentTime().hour());
}

void AppSettings::overrideTheme(const QString &mode, bool highContrast)
{
    m_persist = false;
    setThemeMode(mode);
    setHighContrast(highContrast);
}

// ---- Tela ---------------------------------------------------------------------

void AppSettings::save(const QString &key, const QVariant &v, bool screen)
{
    if (screen ? m_persistScreen : m_persist) m_storage->setValue(key, v);
}

QStringList AppSettings::resolutions()
{
    return {QStringLiteral("1024x600"), QStringLiteral("1280x720"), QStringLiteral("1280x800"),
            QStringLiteral("1920x720"), QStringLiteral("fullscreen")};
}

QString AppSettings::normalizeResolution(const QString &r)
{
    const QString t = r.trimmed().toLower();
    if (t == u"fullscreen") return t;
    static const QRegularExpression re(QStringLiteral("^(\\d{3,4})\\s*[x×*]\\s*(\\d{3,4})$"));
    const auto m = re.match(t);
    if (!m.hasMatch()) return {};
    const int w = m.captured(1).toInt(), h = m.captured(2).toInt();
    if (w < 480 || h < 272 || w > 3840 || h > 2160) return {};
    return QStringLiteral("%1x%2").arg(w).arg(h);
}

QPair<int, int> AppSettings::sizeOf(const QString &resolution)
{
    const QString n = normalizeResolution(resolution);
    if (n.isEmpty() || n == u"fullscreen") return {kDefaultWidth, kDefaultHeight};
    const auto parts = n.split(QLatin1Char('x'));
    return {parts[0].toInt(), parts[1].toInt()};
}

QSize AppSettings::projectionVideoSize(int screenW, int screenH, double uiScale, int marginH, int marginV)
{
    const int w = qRound(screenW - 2 * marginH - (96 + 64) * uiScale);
    const int h = qRound(screenH - 2 * marginV - 40 * uiScale);
    return {std::max(320, w) & ~1, std::max(240, h) & ~1};
}

void AppSettings::setResolution(const QString &r)
{
    const QString n = normalizeResolution(r);
    if (n.isEmpty() || n == m_resolution) return;
    m_resolution = n;
    save(QStringLiteral("screen/resolution"), n, true);
    emit changed();
}

void AppSettings::setUiScale(double s)
{
    s = std::clamp(qRound(s * 100) / 100.0, 0.6, 2.0);
    if (qFuzzyCompare(s, m_uiScale)) return;
    m_uiScale = s;
    save(QStringLiteral("screen/uiScale"), s, true);
    emit changed();
}

void AppSettings::setTextScale(double s)
{
    s = std::clamp(qRound(s * 100) / 100.0, 0.7, 1.6);
    if (qFuzzyCompare(s, m_textScale)) return;
    m_textScale = s;
    save(QStringLiteral("screen/textScale"), s, true);
    emit changed();
}

void AppSettings::setMarginH(int px)
{
    px = std::clamp(px, 0, 120);
    if (px == m_marginH) return;
    m_marginH = px;
    save(QStringLiteral("screen/marginH"), px, true);
    emit changed();
}

void AppSettings::setMarginV(int px)
{
    px = std::clamp(px, 0, 120);
    if (px == m_marginV) return;
    m_marginV = px;
    save(QStringLiteral("screen/marginV"), px, true);
    emit changed();
}

void AppSettings::setNavOnRight(bool v)
{
    if (v == m_navOnRight) return;
    m_navOnRight = v;
    save(QStringLiteral("screen/navOnRight"), v, true);
    emit changed();
}

void AppSettings::resetScreen()
{
    setResolution(QStringLiteral("1280x720"));
    setUiScale(1.0);
    setTextScale(1.0);
    setMarginH(0);
    setMarginV(0);
    setNavOnRight(false);
}

void AppSettings::overrideScreen(const QString &resolution, double uiScale)
{
    m_persistScreen = false;
    if (!resolution.isEmpty()) setResolution(resolution);
    if (uiScale > 0) setUiScale(uiScale);
}
