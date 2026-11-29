#include "audio/CallAudioRouter.h"

#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>
#include <memory>

namespace {
constexpr int kPollMs = 500;
constexpr int kMaxTries = 20; // 10 s

// Processos de verdade (pw-loopback), guardados por id.
struct ProcessTable
{
    QHash<int, QProcess *> procs;
    int next = 1;
};
} // namespace

CallAudioRouter::CallAudioRouter(QObject *parent) : QObject(parent)
{
    m_available = !QStandardPaths::findExecutable(QStringLiteral("pw-dump")).isEmpty()
                  && !QStandardPaths::findExecutable(QStringLiteral("pw-loopback")).isEmpty();
    if (!m_available) m_state = QStringLiteral("unavailable");
    auto table = std::make_shared<ProcessTable>();
    m_run = [](const QString &program, const QStringList &args) {
        QProcess p;
        p.start(program, args);
        if (!p.waitForFinished(3000)) { p.kill(); return QByteArray(); }
        return p.readAllStandardOutput();
    };
    m_start = [this, table](const QString &program, const QStringList &args) {
        auto *p = new QProcess(this);
        p->setProcessChannelMode(QProcess::ForwardedErrorChannel);
        p->start(program, args);
        if (!p->waitForStarted(2000)) { p->deleteLater(); return 0; }
        const int id = table->next++;
        table->procs.insert(id, p);
        return id;
    };
    m_stop = [table](int id) {
        if (QProcess *p = table->procs.take(id)) {
            p->terminate();
            if (!p->waitForFinished(1000)) p->kill();
            p->deleteLater();
        }
    };
    m_poll.setInterval(kPollMs);
    connect(&m_poll, &QTimer::timeout, this, &CallAudioRouter::poll);
}

CallAudioRouter::CallAudioRouter(Runner run, Starter start, Stopper stop, QObject *parent)
    : QObject(parent), m_run(std::move(run)), m_start(std::move(start)), m_stop(std::move(stop))
{
    m_poll.setInterval(kPollMs);
    connect(&m_poll, &QTimer::timeout, this, &CallAudioRouter::poll);
}

CallAudioRouter::~CallAudioRouter()
{
    stopRouting();
}

QString CallAudioRouter::status() const
{
    if (m_state == u"routed") return QStringLiteral("Áudio da ligação pelos alto-falantes da central");
    if (m_state == u"waiting") return QStringLiteral("Ligando o áudio da ligação…");
    if (m_state == u"error") return QStringLiteral("Áudio da ligação não encontrado (veja docs/telefone.md)");
    if (m_state == u"unavailable") return QStringLiteral("Sem PipeWire: o áudio da ligação não é ligado pelo app");
    return {};
}

void CallAudioRouter::setState(const QString &s)
{
    if (s == m_state) return;
    m_state = s;
    emit changed();
}

void CallAudioRouter::setCallActive(bool active, const QString &address)
{
    m_address = address;
    if (active == m_active) return;
    m_active = active;
    if (!m_available) return;
    if (active) {
        m_tries = 0;
        setState(QStringLiteral("waiting"));
        poll();
        if (m_state == u"waiting") m_poll.start();
    } else {
        m_poll.stop();
        stopRouting();
        setState(QStringLiteral("off"));
    }
}

void CallAudioRouter::poll()
{
    if (!m_active) return;
    const QJsonArray dump = QJsonDocument::fromJson(m_run(QStringLiteral("pw-dump"), {})).array();
    const HfpNodes nodes = findHfpNodes(dump, m_address);
    if (nodes.isValid()) {
        m_poll.stop();
        startRouting(nodes);
        return;
    }
    if (++m_tries >= kMaxTries) {
        m_poll.stop();
        setState(QStringLiteral("error"));
        qWarning("Áudio da ligação: nós bluez do viva-voz não apareceram no PipeWire.");
    }
}

void CallAudioRouter::startRouting(const HfpNodes &nodes)
{
    stopRouting();
    m_nodes = nodes;
    for (const QStringList &args : loopbackArgs(nodes)) {
        const int id = m_start(QStringLiteral("pw-loopback"), args);
        if (id > 0) m_processes << id;
    }
    const bool ok = m_processes.size() == 2;
    qInfo().noquote() << "Áudio da ligação:" << (ok ? "ligado" : "falhou") << nodes.source << "/" << nodes.sink;
    setState(ok ? QStringLiteral("routed") : QStringLiteral("error"));
}

void CallAudioRouter::stopRouting()
{
    for (int id : std::as_const(m_processes)) m_stop(id);
    m_processes.clear();
    m_nodes = {};
}

CallAudioRouter::HfpNodes CallAudioRouter::findHfpNodes(const QJsonArray &dump, const QString &address)
{
    const QString wanted = QString(address).toUpper();
    HfpNodes best, any;
    for (const QJsonValue &v : dump) {
        const QJsonObject o = v.toObject();
        if (o.value(QStringLiteral("type")).toString() != u"PipeWire:Interface:Node") continue;
        const QJsonObject p = o.value(QStringLiteral("info")).toObject().value(QStringLiteral("props")).toObject();
        if (p.value(QStringLiteral("device.api")).toString() != u"bluez5") continue;
        // Só viva-voz: A2DP é música (e só tem saída).
        const QString profile = p.value(QStringLiteral("api.bluez5.profile")).toString();
        if (profile.startsWith(u"a2dp")) continue;
        const QString name = p.value(QStringLiteral("node.name")).toString();
        const QString cls = p.value(QStringLiteral("media.class")).toString();
        const QString addr = p.value(QStringLiteral("api.bluez5.address")).toString().toUpper();
        HfpNodes &target = (!wanted.isEmpty() && addr == wanted) ? best : any;
        if (cls == u"Audio/Source" && target.source.isEmpty()) target.source = name;
        else if (cls == u"Audio/Sink" && target.sink.isEmpty()) target.sink = name;
    }
    return best.isValid() ? best : any;
}

QList<QStringList> CallAudioRouter::loopbackArgs(const HfpNodes &n)
{
    // Viva-voz é mono. -C/-P escolhem a fonte/destino pelo nome do nó.
    const QStringList mono{QStringLiteral("--channels=1"), QStringLiteral("--channel-map=[ MONO ]")};
    return {
        // Voz do celular -> alto-falantes (saída padrão, papel "comunicação").
        QStringList{QStringLiteral("--name=headunit-ligacao-voz"), QStringLiteral("-C"), n.source}
            + mono
            + QStringList{QStringLiteral("--playback-props=media.role=Communication node.description=\"Ligação (voz)\"")},
        // Microfone (entrada padrão) -> celular.
        QStringList{QStringLiteral("--name=headunit-ligacao-microfone"), QStringLiteral("-P"), n.sink}
            + mono
            + QStringList{QStringLiteral("--capture-props=media.role=Communication node.description=\"Ligação (microfone)\"")},
    };
}
