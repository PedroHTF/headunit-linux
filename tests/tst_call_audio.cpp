#include "audio/CallAudioRouter.h"

#include <QJsonDocument>
#include <QtTest>

namespace {
// Trecho do `pw-dump` durante uma ligação (backend oFono): A2DP + os dois nós do viva-voz.
const char *kDump = R"([
 {"id": 30, "type": "PipeWire:Interface:Node", "info": {"props": {
   "node.name": "alsa_output.pci-0000_00_1f.3.analog-stereo", "media.class": "Audio/Sink"}}},
 {"id": 51, "type": "PipeWire:Interface:Node", "info": {"props": {
   "node.name": "bluez_output.AA_BB_CC_DD_EE_01.1", "media.class": "Audio/Sink", "device.api": "bluez5",
   "api.bluez5.profile": "a2dp-sink", "api.bluez5.address": "AA:BB:CC:DD:EE:01"}}},
 {"id": 61, "type": "PipeWire:Interface:Node", "info": {"props": {
   "node.name": "bluez_input.AA_BB_CC_DD_EE_99.0", "media.class": "Audio/Source", "device.api": "bluez5",
   "api.bluez5.profile": "audio-gateway", "api.bluez5.address": "AA:BB:CC:DD:EE:99"}}},
 {"id": 62, "type": "PipeWire:Interface:Node", "info": {"props": {
   "node.name": "bluez_output.AA_BB_CC_DD_EE_99.1", "media.class": "Audio/Sink", "device.api": "bluez5",
   "api.bluez5.profile": "audio-gateway", "api.bluez5.address": "AA:BB:CC:DD:EE:99"}}},
 {"id": 71, "type": "PipeWire:Interface:Node", "info": {"props": {
   "node.name": "bluez_input.AA_BB_CC_DD_EE_01.0", "media.class": "Audio/Source", "device.api": "bluez5",
   "api.bluez5.profile": "audio-gateway", "api.bluez5.address": "AA:BB:CC:DD:EE:01"}}},
 {"id": 72, "type": "PipeWire:Interface:Node", "info": {"props": {
   "node.name": "bluez_output.AA_BB_CC_DD_EE_01.0", "media.class": "Audio/Sink", "device.api": "bluez5",
   "api.bluez5.profile": "audio-gateway", "api.bluez5.address": "AA:BB:CC:DD:EE:01"}}},
 {"id": 80, "type": "PipeWire:Interface:Link", "info": {}}
])";
QJsonArray dump() { return QJsonDocument::fromJson(kDump).array(); }
}

class TestCallAudio : public QObject
{
    Q_OBJECT
private slots:
    void findsHandsFreeNodes()
    {
        // Sem endereço: o primeiro par de viva-voz completo (ignora o A2DP).
        auto any = CallAudioRouter::findHfpNodes(dump());
        QCOMPARE(any.source, QStringLiteral("bluez_input.AA_BB_CC_DD_EE_99.0"));
        QCOMPARE(any.sink, QStringLiteral("bluez_output.AA_BB_CC_DD_EE_99.1"));
        // Com o endereço do celular da ligação: os dele.
        auto mine = CallAudioRouter::findHfpNodes(dump(), QStringLiteral("aa:bb:cc:dd:ee:01"));
        QCOMPARE(mine.source, QStringLiteral("bluez_input.AA_BB_CC_DD_EE_01.0"));
        QCOMPARE(mine.sink, QStringLiteral("bluez_output.AA_BB_CC_DD_EE_01.0"));
        QVERIFY(!CallAudioRouter::findHfpNodes(QJsonArray()).isValid());
    }

    void loopbackCommands()
    {
        const auto args = CallAudioRouter::loopbackArgs({QStringLiteral("in.0"), QStringLiteral("out.1")});
        QCOMPARE(args.size(), 2);
        QCOMPARE(args[0].mid(1, 2), (QStringList{"-C", "in.0"}));  // voz do celular -> alto-falantes
        QCOMPARE(args[1].mid(1, 2), (QStringList{"-P", "out.1"})); // microfone -> celular
        QVERIFY(args[0].contains(QStringLiteral("--channels=1")));
    }

    void routesDuringTheCall()
    {
        int dumps = 0;
        QList<QStringList> started;
        QList<int> stopped;
        CallAudioRouter router(
            [&](const QString &program, const QStringList &) {
                if (program != u"pw-dump") return QByteArray();
                // Os nós só aparecem na 3ª consulta (o canal de voz demora a abrir).
                return ++dumps >= 3 ? QByteArray(kDump) : QByteArray("[]");
            },
            [&](const QString &, const QStringList &args) { started << args; return int(started.size()); },
            [&](int id) { stopped << id; });

        QCOMPARE(router.state(), QStringLiteral("off"));
        router.setCallActive(true, QStringLiteral("AA:BB:CC:DD:EE:01"));
        QCOMPARE(router.state(), QStringLiteral("waiting"));
        QTRY_COMPARE(router.state(), QStringLiteral("routed"));
        QCOMPARE(started.size(), 2);
        QVERIFY(started[0].join(' ').contains(QStringLiteral("bluez_input.AA_BB_CC_DD_EE_01.0")));
        QVERIFY(!router.status().isEmpty());

        router.setCallActive(false);
        QCOMPARE(router.state(), QStringLiteral("off"));
        QCOMPARE(stopped, (QList<int>{1, 2}));
    }

    void givesUpWhenNodesNeverAppear()
    {
        CallAudioRouter router([](const QString &, const QStringList &) { return QByteArray("[]"); },
                               [](const QString &, const QStringList &) { return 1; }, [](int) {});
        router.setCallActive(true);
        QTRY_COMPARE_WITH_TIMEOUT(router.state(), QStringLiteral("error"), 15000);
    }
};

QTEST_GUILESS_MAIN(TestCallAudio)
#include "tst_call_audio.moc"
