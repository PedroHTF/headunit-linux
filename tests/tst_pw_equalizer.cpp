#include "audio/PipeWireEqualizer.h"

#include <QSettings>
#include <QTemporaryDir>
#include <QJsonDocument>
#include <QtTest>

namespace {
QByteArray dumpWithEq(int id)
{
    return QStringLiteral(R"([{"id": 5, "type": "PipeWire:Interface:Node", "info": {"props": {"node.name": "alsa_output.x"}}},
                              {"id": %1, "type": "PipeWire:Interface:Node", "info": {"props": {"node.name": "headunit_eq"}}}])")
        .arg(id).toUtf8();
}
}

class TestPwEqualizer : public QObject
{
    Q_OBJECT
private slots:
    void configHasTheWholeChain()
    {
        QTemporaryDir dir;
        QSettings storage(dir.filePath("s.ini"), QSettings::IniFormat);
        Equalizer eq(&storage);
        eq.applyPreset(QStringLiteral("Rock"));
        const QString conf = PipeWireEqualizer::configText(eq);
        QCOMPARE(conf.count(QStringLiteral("bq_peaking")), 10);
        QVERIFY(conf.contains(QStringLiteral("name = eq1 label = bq_peaking control = { \"Freq\" = 31 \"Q\" = 1.41 \"Gain\" = 5.00 }")));
        QVERIFY(conf.contains(QStringLiteral("name = eq10 label = bq_peaking control = { \"Freq\" = 16000")));
        QVERIFY(conf.contains(QStringLiteral("{ output = \"loud_low:Out\" input = \"eq1:In\" }")));
        QVERIFY(conf.contains(QStringLiteral("{ output = \"eq10:Out\" input = \"loud_high:In\" }")));
        QVERIFY(conf.contains(QStringLiteral("node.name = \"headunit_eq\" media.class = Audio/Sink")));
    }

    void paramsAndBalance()
    {
        QTemporaryDir dir;
        QSettings storage(dir.filePath("s.ini"), QSettings::IniFormat);
        Equalizer eq(&storage);
        eq.setGain(2, -3.5);
        eq.setLoudness(true);
        const QString pod = PipeWireEqualizer::paramsPod(eq);
        QVERIFY(pod.startsWith(QStringLiteral("\"eq1:Gain\" 0.00 \"eq2:Gain\" 0.00 \"eq3:Gain\" -3.50")));
        QVERIFY(pod.contains(QStringLiteral("\"loud_low:Gain\" 6.00")));
        QCOMPARE(PipeWireEqualizer::balanceVolumes(0), qMakePair(1.0, 1.0));
        QCOMPARE(PipeWireEqualizer::balanceVolumes(0.25), qMakePair(0.75, 1.0)); // para a direita
        QCOMPARE(PipeWireEqualizer::balanceVolumes(-1), qMakePair(1.0, 0.0));
        QCOMPARE(PipeWireEqualizer::findNodeId(QJsonDocument::fromJson(dumpWithEq(77)).array(), "headunit_eq"), 77);
    }

    void startsAppliesAndFollowsChanges()
    {
        QTemporaryDir dir;
        QSettings storage(dir.filePath("s.ini"), QSettings::IniFormat);
        Equalizer eq(&storage);
        QList<QStringList> commands;
        QStringList started;
        int dumps = 0;
        PipeWireEqualizer engine(
            &eq, dir.filePath("pw"),
            [&](const QString &program, const QStringList &args) {
                commands << (QStringList{program} + args);
                if (program == u"pw-dump") return ++dumps >= 3 ? dumpWithEq(42) : QByteArray("[]");
                return QByteArray();
            },
            [&](const QString &program, const QStringList &args) { started = QStringList{program} + args; return true; });

        engine.start();
        QCOMPARE(started.value(0), QStringLiteral("pipewire"));
        QVERIFY(QFile::exists(started.value(2)));
        QCOMPARE(engine.state(), QStringLiteral("starting"));
        QTRY_COMPARE(engine.state(), QStringLiteral("active"));
        QVERIFY(commands.contains(QStringList{"wpctl", "set-default", "42"}));

        commands.clear();
        eq.applyPreset(QStringLiteral("Graves+"));
        eq.setBalance(0.5);
        QTRY_VERIFY(!commands.isEmpty());
        QTest::qWait(150);
        // Várias mudanças seguidas viram um set-param só, com tudo.
        QCOMPARE(commands.size(), 1);
        const QStringList c = commands.first();
        QCOMPARE(c.mid(0, 4), (QStringList{"pw-cli", "set-param", "42", "Props"}));
        QVERIFY(c[4].contains(QStringLiteral("\"eq1:Gain\" 7.00")));
        QVERIFY(c[4].contains(QStringLiteral("channelVolumes = [ 0.50 1.00 ]")));
    }
};

QTEST_GUILESS_MAIN(TestPwEqualizer)
#include "tst_pw_equalizer.moc"
