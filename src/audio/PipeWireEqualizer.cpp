#include "audio/PipeWireEqualizer.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>

namespace {
constexpr int kPollMs = 300;
constexpr int kMaxTries = 20;
const QString kQ = QStringLiteral("1.41"); // ~1 oitava por banda

QString num(double v) { return QString::number(v, 'f', 2); }
} // namespace

PipeWireEqualizer::PipeWireEqualizer(Equalizer *eq, const QString &configDir, QObject *parent)
    : QObject(parent), m_eq(eq), m_configDir(configDir)
{
    for (const char *tool : {"pipewire", "pw-cli", "pw-dump"})
        if (QStandardPaths::findExecutable(QString::fromLatin1(tool)).isEmpty()) m_available = false;
    m_run = [](const QString &program, const QStringList &args) {
        QProcess p;
        p.start(program, args);
        if (!p.waitForFinished(3000)) { p.kill(); return QByteArray(); }
        return p.readAllStandardOutput();
    };
    m_start = [this](const QString &program, const QStringList &args) {
        auto *p = new QProcess(this);
        p->setProcessChannelMode(QProcess::ForwardedErrorChannel);
        p->start(program, args);
        if (!p->waitForStarted(2000)) { p->deleteLater(); return false; }
        connect(p, &QProcess::finished, this, [this] {
            if (m_state == u"active" || m_state == u"starting") setState(QStringLiteral("error"));
        });
        m_process = p;
        return true;
    };
    init();
}

PipeWireEqualizer::PipeWireEqualizer(Equalizer *eq, const QString &configDir, Runner run, Starter start, QObject *parent)
    : QObject(parent), m_eq(eq), m_configDir(configDir), m_run(std::move(run)), m_start(std::move(start))
{
    init();
}

void PipeWireEqualizer::init()
{
    m_poll.setInterval(kPollMs);
    connect(&m_poll, &QTimer::timeout, this, &PipeWireEqualizer::poll);
    // Arrastar um controle gera muitas mudanças: aplica no máximo a cada 80 ms.
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(80);
    connect(&m_debounce, &QTimer::timeout, this, &PipeWireEqualizer::apply);
    connect(m_eq, &Equalizer::changed, &m_debounce, qOverload<>(&QTimer::start));
}

PipeWireEqualizer::~PipeWireEqualizer()
{
    if (auto *p = qobject_cast<QProcess *>(m_process)) {
        p->disconnect(this);
        p->terminate();
        if (!p->waitForFinished(1000)) p->kill();
    }
}

QString PipeWireEqualizer::status() const
{
    if (m_state == u"active") return QStringLiteral("Aplicado pelo PipeWire (saída \"Equalizador da central\").");
    if (m_state == u"starting") return QStringLiteral("Ligando o equalizador no PipeWire…");
    if (m_state == u"error") return QStringLiteral("O filtro do PipeWire não subiu: ajustes só guardados.");
    return QStringLiteral("Sem PipeWire (ex.: Windows): os ajustes são guardados mas não alteram o som. "
                          "Na central, aplicados pelo PipeWire ou pelo DSP.");
}

void PipeWireEqualizer::setState(const QString &s)
{
    if (s == m_state) return;
    m_state = s;
    emit changed();
}

QString PipeWireEqualizer::configPath() const { return QDir(m_configDir).filePath(QStringLiteral("headunit-eq.conf")); }

void PipeWireEqualizer::start()
{
    if (!m_available) return;
    QDir().mkpath(m_configDir);
    QFile f(configPath());
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        setState(QStringLiteral("error"));
        return;
    }
    f.write(configText(*m_eq).toUtf8());
    f.close();
    // Se sobrou um filtro de uma execução anterior, ele continua servindo.
    const int existing = findNodeId(QJsonDocument::fromJson(m_run(QStringLiteral("pw-dump"), {})).array(),
                                    QString::fromLatin1(kNodeName));
    if (existing < 0 && !m_start(QStringLiteral("pipewire"), {QStringLiteral("-c"), configPath()})) {
        setState(QStringLiteral("error"));
        return;
    }
    m_tries = 0;
    setState(QStringLiteral("starting"));
    poll();
    if (m_state == u"starting") m_poll.start();
}

void PipeWireEqualizer::poll()
{
    const int id = findNodeId(QJsonDocument::fromJson(m_run(QStringLiteral("pw-dump"), {})).array(),
                              QString::fromLatin1(kNodeName));
    if (id >= 0) {
        m_poll.stop();
        m_nodeId = id;
        // Tudo passa pelo equalizador: mídia, rádio e o áudio do dongle.
        m_run(QStringLiteral("wpctl"), {QStringLiteral("set-default"), QString::number(id)});
        setState(QStringLiteral("active"));
        apply();
        return;
    }
    if (++m_tries >= kMaxTries) {
        m_poll.stop();
        setState(QStringLiteral("error"));
        qWarning("Equalizador: o nó headunit_eq não apareceu no PipeWire.");
    }
}

void PipeWireEqualizer::apply()
{
    if (m_state != u"active" || m_nodeId < 0) return;
    const auto [l, r] = balanceVolumes(m_eq->balance());
    const QString props = QStringLiteral("{ params = [ %1 ] channelVolumes = [ %2 %3 ] }")
                              .arg(paramsPod(*m_eq), num(l), num(r));
    m_run(QStringLiteral("pw-cli"), {QStringLiteral("set-param"), QString::number(m_nodeId), QStringLiteral("Props"), props});
}

QString PipeWireEqualizer::paramsPod(const Equalizer &eq)
{
    QStringList parts;
    const QVector<double> g = eq.gains();
    for (int i = 0; i < g.size(); ++i) parts << QStringLiteral("\"eq%1:Gain\" %2").arg(i + 1).arg(num(g[i]));
    parts << QStringLiteral("\"loud_low:Gain\" %1").arg(num(eq.loudness() ? kLoudnessBassDb : 0));
    parts << QStringLiteral("\"loud_high:Gain\" %1").arg(num(eq.loudness() ? kLoudnessTrebleDb : 0));
    return parts.join(QLatin1Char(' '));
}

QPair<double, double> PipeWireEqualizer::balanceVolumes(double balance)
{
    balance = qBound(-1.0, balance, 1.0);
    // Centro = 1/1; para a direita, abaixa a esquerda (e vice-versa).
    return {balance > 0 ? 1.0 - balance : 1.0, balance < 0 ? 1.0 + balance : 1.0};
}

int PipeWireEqualizer::findNodeId(const QJsonArray &dump, const QString &name)
{
    for (const QJsonValue &v : dump) {
        const QJsonObject o = v.toObject();
        if (o.value(QStringLiteral("type")).toString() != u"PipeWire:Interface:Node") continue;
        const QJsonObject p = o.value(QStringLiteral("info")).toObject().value(QStringLiteral("props")).toObject();
        if (p.value(QStringLiteral("node.name")).toString() == name) return o.value(QStringLiteral("id")).toInt(-1);
    }
    return -1;
}

QString PipeWireEqualizer::configText(const Equalizer &eq)
{
    QString nodes, links;
    const QVector<int> f = Equalizer::frequencies();
    const QVector<double> g = eq.gains();
    auto node = [&](const QString &name, const QString &label, int hz, double gain, const QString &q) {
        nodes += QStringLiteral("          { type = builtin name = %1 label = %2 control = { \"Freq\" = %3 \"Q\" = %4 \"Gain\" = %5 } }\n")
                     .arg(name, label).arg(hz).arg(q, num(gain));
    };
    node(QStringLiteral("loud_low"), QStringLiteral("bq_lowshelf"), 80, eq.loudness() ? kLoudnessBassDb : 0, QStringLiteral("0.7"));
    for (int i = 0; i < f.size(); ++i) node(QStringLiteral("eq%1").arg(i + 1), QStringLiteral("bq_peaking"), f[i], g.value(i), kQ);
    node(QStringLiteral("loud_high"), QStringLiteral("bq_highshelf"), 10000, eq.loudness() ? kLoudnessTrebleDb : 0, QStringLiteral("0.7"));
    QStringList chain{QStringLiteral("loud_low")};
    for (int i = 0; i < f.size(); ++i) chain << QStringLiteral("eq%1").arg(i + 1);
    chain << QStringLiteral("loud_high");
    for (int i = 0; i + 1 < chain.size(); ++i)
        links += QStringLiteral("          { output = \"%1:Out\" input = \"%2:In\" }\n").arg(chain[i], chain[i + 1]);

    return QStringLiteral(
               "# Gerado pelo HeadUnit (src/audio/PipeWireEqualizer.cpp). Não edite: é refeito ao abrir o app.\n"
               "context.properties = { log.level = 0 }\n"
               "context.spa-libs = { audio.convert.* = audioconvert/libspa-audioconvert support.* = support/libspa-support }\n"
               "context.modules = [\n"
               "  { name = libpipewire-module-protocol-native }\n"
               "  { name = libpipewire-module-client-node }\n"
               "  { name = libpipewire-module-adapter }\n"
               "  { name = libpipewire-module-filter-chain\n"
               "    args = {\n"
               "      node.description = \"Equalizador da central\"\n"
               "      media.name = \"Equalizador da central\"\n"
               "      filter.graph = {\n"
               "        nodes = [\n%1"
               "        ]\n"
               "        links = [\n%2"
               "        ]\n"
               "      }\n"
               "      audio.channels = 2\n"
               "      audio.position = [ FL FR ]\n"
               "      capture.props = { node.name = \"%3\" media.class = Audio/Sink }\n"
               "      playback.props = { node.name = \"%3_saida\" node.passive = true }\n"
               "    }\n"
               "  }\n"
               "]\n")
        .arg(nodes, links, QString::fromLatin1(kNodeName));
}
