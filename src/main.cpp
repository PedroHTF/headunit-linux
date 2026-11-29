#include "app/AppController.h"
#include "app/AppSettings.h"
#include "camera/CameraSettings.h"
#include "camera/ReverseCameraItem.h"
#include "logo/LogoManager.h"
#include "audio/Equalizer.h"
#include "audio/CallAudioRouter.h"
#include "audio/PipeWireEqualizer.h"
#include "hal/SimulatedPhoneHal.h"
#include "hal/SimulatedBluetoothHal.h"
#ifdef HEADUNIT_HAVE_DBUS
#include "hal/OfonoPhoneHal.h"
#include "hal/BluezBluetoothHal.h"
#endif
#include "projection/ProjectionController.h"
#include "projection/ProjectionView.h"
#include "hal/SimulatedRadioHal.h"
#include "hal/SimulatedVehicleHal.h"
#include "media/MediaLibrary.h"
#include "media/MediaPlayerController.h"
#include "perf/PerfMonitor.h"

#include <QCommandLineParser>
#include <memory>
#include <QDir>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QScreen>
#include <QStandardPaths>
#include <QTimer>

int main(int argc, char *argv[])
{
    QElapsedTimer sinceStart;
    sinceStart.start();

    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(QStringLiteral("HeadUnit"));
    QGuiApplication::setApplicationVersion(QStringLiteral(PROJECT_VERSION_STRING));

    QCommandLineParser cli;
    cli.setApplicationDescription(QStringLiteral("Central multimídia — ambiente de desenvolvimento"));
    cli.addHelpOption();
    cli.addVersionOption();
    const QCommandLineOption mediaOpt(QStringLiteral("media"),
        QStringLiteral("Pasta que simula o pendrive USB (padrão: ~/HeadUnitUSB)."), QStringLiteral("pasta"));
    const QCommandLineOption noSimOpt(QStringLiteral("no-simulator"), QStringLiteral("Não abre a janela do simulador."));
    const QCommandLineOption fullOpt(QStringLiteral("fullscreen"), QStringLiteral("Tela cheia (como na central)."));
    const QCommandLineOption pageOpt(QStringLiteral("page"),
        QStringLiteral("Tela inicial: 0 Início, 1 Mídia, 2 Rádio, 3 Telefone, 4 Veículo, 5 Projeção, 6 Configurações."), QStringLiteral("n"), QStringLiteral("0"));
    const QCommandLineOption gearOpt(QStringLiteral("gear"), QStringLiteral("Marcha inicial do simulador (P, R, N, D)."), QStringLiteral("marcha"));
    const QCommandLineOption steerOpt(QStringLiteral("steering"), QStringLiteral("Ângulo inicial do volante no simulador."), QStringLiteral("graus"));
    const QCommandLineOption splashOpt(QStringLiteral("splash"), QStringLiteral("Mostra o logo mesmo com --screenshot."));
    const QCommandLineOption setupOpt(QStringLiteral("camera-setup"), QStringLiteral("Abre direto o ajuste da câmera de ré."));
    const QCommandLineOption shotOpt(QStringLiteral("screenshot"),
        QStringLiteral("Salva uma captura da tela principal em <arquivo> e sai (testes/documentação)."), QStringLiteral("arquivo"));
    const QCommandLineOption themeOpt(QStringLiteral("theme"), QStringLiteral("Tema só nesta execução: light, dark ou auto."), QStringLiteral("tema"));
    const QCommandLineOption hcOpt(QStringLiteral("high-contrast"), QStringLiteral("Alto contraste só nesta execução."));
    const QCommandLineOption dongleOpt(QStringLiteral("dongle"),
        QStringLiteral("Dongle CarPlay/Android Auto: sim (padrão no PC) ou usb (dongle real)."), QStringLiteral("tipo"), QStringLiteral("sim"));
    const QCommandLineOption projOpt(QStringLiteral("projection"),
        QStringLiteral("Dongle simulado: conecta um celular (carplay ou androidauto)."), QStringLiteral("tipo"));
    const QCommandLineOption eqOpt(QStringLiteral("equalizer"), QStringLiteral("Abre direto o equalizador."));
    const QCommandLineOption callOpt(QStringLiteral("call"), QStringLiteral("Simula uma ligação: incoming ou active."), QStringLiteral("estado"));
    const QCommandLineOption ignOpt(QStringLiteral("ignition"), QStringLiteral("Ignição inicial do simulador (OFF, ACC, ON)."), QStringLiteral("estado"));
    const QCommandLineOption radioOpt(QStringLiteral("radio-on"), QStringLiteral("Começa com o rádio ligado (fonte Rádio)."));
    const QCommandLineOption tabOpt(QStringLiteral("media-tab"), QStringLiteral("Aba inicial da Mídia: 0 Músicas, 1 Vídeos, 2 Pastas."), QStringLiteral("n"), QStringLiteral("0"));
    const QCommandLineOption simShotOpt(QStringLiteral("screenshot-simulator"),
        QStringLiteral("Com --screenshot, salva também a janela do simulador em <arquivo>."), QStringLiteral("arquivo"));
    const QCommandLineOption phoneOpt(QStringLiteral("phone"),
        QStringLiteral("Telefone: auto (oFono se houver), ofono ou sim (simulado)."), QStringLiteral("modo"), QStringLiteral("auto"));
    const QCommandLineOption resOpt(QStringLiteral("resolution"),
        QStringLiteral("Resolução da janela só nesta execução (ex.: 1280x720, 1024x600, fullscreen)."), QStringLiteral("LxA"));
    const QCommandLineOption scaleOpt(QStringLiteral("scale"),
        QStringLiteral("Escala da interface só nesta execução (ex.: 1.25)."), QStringLiteral("fator"));
    const QCommandLineOption btOpt(QStringLiteral("bluetooth"),
        QStringLiteral("Bluetooth: auto (BlueZ se houver), bluez ou sim (simulado)."), QStringLiteral("modo"), QStringLiteral("auto"));
    const QCommandLineOption btPageOpt(QStringLiteral("bluetooth-page"), QStringLiteral("Abre direto a tela de aparelhos Bluetooth."));
    const QCommandLineOption pairOpt(QStringLiteral("pairing"), QStringLiteral("Bluetooth simulado: mostra um pedido de pareamento."));
    cli.addOptions({btOpt, btPageOpt, pairOpt, resOpt, scaleOpt, mediaOpt, noSimOpt, fullOpt, pageOpt, shotOpt, gearOpt, steerOpt, splashOpt, setupOpt,
                    ignOpt, radioOpt, tabOpt, simShotOpt, themeOpt, hcOpt, eqOpt, callOpt,
                    dongleOpt, projOpt, phoneOpt});
    cli.process(app);

    QString mediaDir = cli.value(mediaOpt);
    if (mediaDir.isEmpty())
        mediaDir = qEnvironmentVariable("HEADUNIT_MEDIA_DIR");
    if (mediaDir.isEmpty())
        mediaDir = QDir(QStandardPaths::writableLocation(QStandardPaths::HomeLocation)).filePath(QStringLiteral("HeadUnitUSB"));
    QDir().mkpath(mediaDir);

    // ---- Montagem: troque as classes Simulated* pelas reais na central. -------
    SimulatedVehicleHal vehicle;
    SimulatedRadioHal radio;
    MediaLibrary library;
    library.setRootPath(QDir::toNativeSeparators(mediaDir));
    MediaPlayerController player(&library);
    if (cli.isSet(gearOpt)) vehicle.setGearByName(cli.value(gearOpt));
    if (cli.isSet(steerOpt)) vehicle.setSteering(cli.value(steerOpt).toDouble());
    if (cli.isSet(ignOpt)) vehicle.setIgnitionByName(cli.value(ignOpt));
    // Telefone: oFono (Bluetooth real) quando existir no sistema; senão, o simulado.
    std::unique_ptr<PhoneHal> phoneHal;
    SimulatedPhoneHal *simPhone = nullptr;
    QString phoneMode = cli.value(phoneOpt);
    if (phoneMode == u"auto") phoneMode = qEnvironmentVariable("HEADUNIT_PHONE", QStringLiteral("auto"));
#ifdef HEADUNIT_HAVE_DBUS
    if (phoneMode == u"ofono" || (phoneMode == u"auto" && OfonoPhoneHal::isAvailable(QDBusConnection::systemBus())))
        phoneHal = std::make_unique<OfonoPhoneHal>(QDBusConnection::systemBus(), QDBusConnection::sessionBus());
#else
    if (phoneMode == u"ofono") qWarning("Telefone: compilado sem D-Bus; usando o simulado.");
#endif
    if (!phoneHal) {
        auto sim = std::make_unique<SimulatedPhoneHal>();
        simPhone = sim.get();
        phoneHal = std::move(sim);
    }
    qInfo().noquote() << "Telefone:" << phoneHal->name();
    PhoneHal &phone = *phoneHal;

    // Bluetooth (parear/conectar): BlueZ quando existir; senão, o simulado.
    std::unique_ptr<BluetoothHal> btHal;
    SimulatedBluetoothHal *simBt = nullptr;
    QString btMode = cli.value(btOpt);
    if (btMode == u"auto") btMode = qEnvironmentVariable("HEADUNIT_BLUETOOTH", QStringLiteral("auto"));
#ifdef HEADUNIT_HAVE_DBUS
    if (btMode == u"bluez" || (btMode == u"auto" && BluezBluetoothHal::serviceAvailable(QDBusConnection::systemBus())))
        btHal = std::make_unique<BluezBluetoothHal>(QDBusConnection::systemBus());
#endif
    if (!btHal) {
        auto sim = std::make_unique<SimulatedBluetoothHal>();
        simBt = sim.get();
        btHal = std::move(sim);
    }
    qInfo().noquote() << "Bluetooth:" << btHal->name();
    // Celular recém-pareado: baixa a agenda assim que o telefone conectar.
    QObject::connect(btHal.get(), &BluetoothHal::devicePaired, &phone, [&phone] {
        QTimer::singleShot(3000, &phone, [&phone] { if (phone.isConnected()) phone.refreshPhonebook(); });
    });
    if (cli.isSet(pairOpt) && simBt) simBt->simulateIncomingPairing();
    // Áudio da ligação (PipeWire): só com o telefone real; o simulado não tem som.
    CallAudioRouter callAudio;
    if (!phone.isSimulated()) {
        QObject::connect(&phone, &PhoneHal::changed, &callAudio, [&phone, &callAudio] {
            const QString s = phone.callState();
            callAudio.setCallActive(s == u"active" || s == u"dialing", phone.deviceAddress());
        });
    }
    Equalizer equalizer;
    // Equalizador de verdade pelo PipeWire (no Windows/sem PipeWire só guarda os valores).
    PipeWireEqualizer eqEngine(&equalizer, QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation));
    if (!cli.isSet(shotOpt) && qEnvironmentVariable("HEADUNIT_EQ") != u"off") eqEngine.start();
    AppSettings settings;
    if (cli.isSet(themeOpt) || cli.isSet(hcOpt))
        settings.overrideTheme(cli.isSet(themeOpt) ? cli.value(themeOpt) : settings.themeMode(), cli.isSet(hcOpt));
    if (cli.isSet(resOpt) || cli.isSet(scaleOpt))
        settings.overrideScreen(cli.value(resOpt), cli.value(scaleOpt).toDouble());
    CameraSettings cameraSettings;
    LogoManager logo(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
    AppController controller(&vehicle, &radio, &player, &settings, &phone);
    const bool cli_fullscreen = cli.isSet(fullOpt);
    ProjectionController projection(cli.value(dongleOpt) != u"usb");
    // Vídeo pedido ao celular = área da tela Projeção (vale na próxima conexão do dongle).
    auto updateVideoSize = [&settings, &projection, cli_fullscreen] {
        int w = settings.screenWidth(), h = settings.screenHeight();
        if (settings.fullscreen() || cli_fullscreen) {
            if (QScreen *s = QGuiApplication::primaryScreen()) { w = s->size().width(); h = s->size().height(); }
        }
        const QSize v = AppSettings::projectionVideoSize(w, h, settings.uiScale(), settings.marginH(), settings.marginV());
        projection.setVideoSize(v.width(), v.height());
    };
    updateVideoSize();
    QObject::connect(&settings, &AppSettings::changed, &projection, updateVideoSize);
    controller.setProjection(&projection);
    projection.start();
    if (cli.isSet(projOpt))
        QTimer::singleShot(400, &projection, [&projection, t = cli.value(projOpt)] { projection.simulatePhone(t); });
    PerfMonitor perf(sinceStart);
    if (cli.isSet(callOpt) && simPhone) {
        simPhone->simulateIncoming(QStringLiteral("+55 11 98765-4321"));
        if (cli.value(callOpt) == u"active") simPhone->accept();
    }
    if (cli.isSet(radioOpt)) {
        controller.onRadioStarted();
        radio.tune(94700);
        radio.powerOn();
    }

    QQuickStyle::setStyle(QStringLiteral("Basic"));
    qmlRegisterType<ProjectionView>("HeadUnit.Projection", 1, 0, "ProjectionView");
    qmlRegisterUncreatableType<ProjectionController>("HeadUnit.Projection", 1, 0, "ProjectionController", QStringLiteral("Use projection"));
    qmlRegisterType<ReverseCameraItem>("HeadUnit.Camera", 1, 0, "ReverseCamera");
    qmlRegisterUncreatableType<CameraSettings>("HeadUnit.Camera", 1, 0, "CameraSettings", QStringLiteral("Use cameraSettings"));
    QQmlApplicationEngine engine;
    QQmlContext *ctx = engine.rootContext();
    ctx->setContextProperty(QStringLiteral("vehicle"), &vehicle);
    ctx->setContextProperty(QStringLiteral("simVehicle"), &vehicle);
    ctx->setContextProperty(QStringLiteral("radio"), &radio);
    ctx->setContextProperty(QStringLiteral("library"), &library);
    ctx->setContextProperty(QStringLiteral("player"), &player);
    ctx->setContextProperty(QStringLiteral("app"), &controller);
    ctx->setContextProperty(QStringLiteral("perf"), &perf);
    ctx->setContextProperty(QStringLiteral("settings"), &settings);
    ctx->setContextProperty(QStringLiteral("phone"), &phone);
    ctx->setContextProperty(QStringLiteral("simPhone"), simPhone); // nulo com o telefone real
    ctx->setContextProperty(QStringLiteral("equalizer"), &equalizer);
    ctx->setContextProperty(QStringLiteral("callAudio"), &callAudio);
    ctx->setContextProperty(QStringLiteral("eqEngine"), &eqEngine);
    ctx->setContextProperty(QStringLiteral("bluetooth"), btHal.get());
    ctx->setContextProperty(QStringLiteral("simBluetooth"), simBt); // nulo com o BlueZ
    ctx->setContextProperty(QStringLiteral("startBluetooth"), cli.isSet(btPageOpt));
    ctx->setContextProperty(QStringLiteral("projection"), &projection);
    ctx->setContextProperty(QStringLiteral("startEqualizer"), cli.isSet(eqOpt));
    ctx->setContextProperty(QStringLiteral("cameraSettings"), &cameraSettings);
    ctx->setContextProperty(QStringLiteral("logo"), &logo);
    // Numa captura de tela o logo atrapalharia; --splash força.
    ctx->setContextProperty(QStringLiteral("showSplashOnStart"), !cli.isSet(shotOpt) || cli.isSet(splashOpt));
    ctx->setContextProperty(QStringLiteral("startCameraSetup"), cli.isSet(setupOpt));
    ctx->setContextProperty(QStringLiteral("showSimulator"), !cli.isSet(noSimOpt));
    ctx->setContextProperty(QStringLiteral("startFullscreen"), cli.isSet(fullOpt));
    ctx->setContextProperty(QStringLiteral("startPage"), cli.value(pageOpt).toInt());
    ctx->setContextProperty(QStringLiteral("startMediaTab"), cli.value(tabOpt).toInt());

    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.load(QUrl(QStringLiteral("qrc:/HeadUnit/Main.qml")));
    if (engine.rootObjects().isEmpty())
        return 1;
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    if (window)
        perf.attach(window);

    if (cli.isSet(shotOpt) && window) {
        const QString file = cli.value(shotOpt);
        const QString simFile = cli.value(simShotOpt);
        QTimer::singleShot(1500, window, [window, file, simFile] {
            if (!simFile.isEmpty()) {
                for (QWindow *w : QGuiApplication::topLevelWindows()) {
                    auto *qw = qobject_cast<QQuickWindow *>(w);
                    if (qw && qw != window && qw->title() == u"Simulador") qw->grabWindow().save(simFile);
                }
            }
            const bool ok = window->grabWindow().save(file);
            qInfo().noquote() << (ok ? "Captura salva em" : "Falha ao salvar") << file;
            QCoreApplication::exit(ok ? 0 : 1);
        });
    }

    return app.exec();
}
