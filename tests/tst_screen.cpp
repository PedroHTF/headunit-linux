#include "app/AppSettings.h"

#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

/** Configurações > Tela: resolução, escala, texto, margens e lado do menu. */
class TestScreen : public QObject
{
    Q_OBJECT
private slots:
    void parsesResolutions()
    {
        QCOMPARE(AppSettings::normalizeResolution(QStringLiteral("1280x720")), QStringLiteral("1280x720"));
        QCOMPARE(AppSettings::normalizeResolution(QStringLiteral(" 1280 × 800 ")), QStringLiteral("1280x800"));
        QCOMPARE(AppSettings::normalizeResolution(QStringLiteral("FullScreen")), QStringLiteral("fullscreen"));
        QVERIFY(AppSettings::normalizeResolution(QStringLiteral("abc")).isEmpty());
        QVERIFY(AppSettings::normalizeResolution(QStringLiteral("100x100")).isEmpty());
        QCOMPARE(AppSettings::sizeOf(QStringLiteral("1024x600")), qMakePair(1024, 600));
        QCOMPARE(AppSettings::sizeOf(QStringLiteral("fullscreen")), qMakePair(1280, 720));
    }

    void defaultsAreTheHeadUnitScreen()
    {
        QTemporaryDir dir;
        QSettings storage(dir.filePath(QStringLiteral("s.ini")), QSettings::IniFormat);
        AppSettings s(&storage);
        QCOMPARE(s.screenWidth(), 1280);
        QCOMPARE(s.screenHeight(), 720);
        QCOMPARE(s.uiScale(), 1.0);
        QVERIFY(!s.navOnRight());
    }

    void savesAndClamps()
    {
        QTemporaryDir dir;
        const QString file = dir.filePath(QStringLiteral("s.ini"));
        {
            QSettings storage(file, QSettings::IniFormat);
            AppSettings s(&storage);
            QSignalSpy spy(&s, &AppSettings::changed);
            s.setResolution(QStringLiteral("1280x800"));
            s.setResolution(QStringLiteral("lixo")); // ignorado
            s.setUiScale(9.0);                       // limitado a 2.0
            s.setTextScale(1.234);                   // arredondado
            s.setMarginH(-5);                        // limitado a 0 (sem mudança)
            s.setMarginV(20);
            s.setNavOnRight(true);
            QCOMPARE(spy.count(), 5);
            QCOMPARE(s.uiScale(), 2.0);
            QCOMPARE(s.textScale(), 1.23);
        }
        QSettings storage(file, QSettings::IniFormat);
        AppSettings s(&storage);
        QCOMPARE(s.resolution(), QStringLiteral("1280x800"));
        QCOMPARE(s.marginV(), 20);
        QVERIFY(s.navOnRight());
        s.resetScreen();
        QCOMPARE(s.resolution(), QStringLiteral("1280x720"));
        QCOMPARE(s.marginV(), 0);
        QVERIFY(!s.navOnRight());
    }

    void overrideDoesNotSave()
    {
        QTemporaryDir dir;
        const QString file = dir.filePath(QStringLiteral("s.ini"));
        {
            QSettings storage(file, QSettings::IniFormat);
            AppSettings s(&storage);
            s.overrideScreen(QStringLiteral("1024x600"), 1.5);
            QCOMPARE(s.screenWidth(), 1024);
            QCOMPARE(s.uiScale(), 1.5);
        }
        QSettings storage(file, QSettings::IniFormat);
        AppSettings s(&storage);
        QCOMPARE(s.screenWidth(), 1280);
        QCOMPARE(s.uiScale(), 1.0);
    }

    void projectionVideoFollowsTheScreen()
    {
        // 1280×720 sem escala: 1280 - 96 (menu) - 64 (botões) = 1120; 720 - 40 (status) = 680.
        QCOMPARE(AppSettings::projectionVideoSize(1280, 720, 1.0, 0, 0), QSize(1120, 680));
        // Antigo 1024×600: o mesmo 864×560 de antes.
        QCOMPARE(AppSettings::projectionVideoSize(1024, 600, 1.0, 0, 0), QSize(864, 560));
        // Escala e margens reduzem a área; o resultado é sempre par.
        const QSize v = AppSettings::projectionVideoSize(1280, 800, 1.25, 15, 10);
        QCOMPARE(v, QSize(1050, 730));
        QCOMPARE(v.width() % 2, 0);
    }
};

QTEST_MAIN(TestScreen)
#include "tst_screen.moc"
