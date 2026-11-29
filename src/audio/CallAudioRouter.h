#pragma once

#include <QJsonArray>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <functional>

/**
 * Áudio da ligação no PipeWire: durante a chamada, liga
 *   voz do celular (nó bluez de entrada)  -> alto-falantes (saída padrão)
 *   microfone (entrada padrão)            -> celular (nó bluez de saída)
 * com dois processos `pw-loopback`, e desliga quando a chamada acaba.
 *
 * Os nós aparecem só depois que o canal de voz (SCO) abre: procura com `pw-dump` a cada
 * meio segundo por até 10 s. Sem PipeWire (Windows, PC sem pw-dump), fica "indisponível"
 * e não faz nada.
 */
class CallAudioRouter : public QObject
{
    Q_OBJECT
    /** "off", "waiting" (procurando os nós), "routed", "unavailable" ou "error". */
    Q_PROPERTY(QString state READ state NOTIFY changed)
    /** Texto curto para a tela da ligação. */
    Q_PROPERTY(QString status READ status NOTIFY changed)

public:
    struct HfpNodes
    {
        QString source; // voz do celular (Audio/Source)
        QString sink;   // vai para o celular (Audio/Sink)
        bool isValid() const { return !source.isEmpty() && !sink.isEmpty(); }
    };

    /** Roda um comando e devolve a saída (troca nos testes). */
    using Runner = std::function<QByteArray(const QString &program, const QStringList &args)>;
    /** Inicia um processo de longa duração; devolve um "id" (>0) ou 0 se falhou. */
    using Starter = std::function<int(const QString &program, const QStringList &args)>;
    using Stopper = std::function<void(int id)>;

    explicit CallAudioRouter(QObject *parent = nullptr);
    /** Para testes: comandos falsos. */
    CallAudioRouter(Runner run, Starter start, Stopper stop, QObject *parent = nullptr);
    ~CallAudioRouter() override;

    QString state() const { return m_state; }
    QString status() const;

    /** Chamada com voz (atendida ou chamando) ou não. [address] ("AA:BB:...") ajuda a escolher o celular. */
    void setCallActive(bool active, const QString &address = QString());

    /** Acha os nós de viva-voz (HFP/HSP) no JSON do `pw-dump`. Prefere o [address], se houver. */
    static HfpNodes findHfpNodes(const QJsonArray &dump, const QString &address = QString());
    /** Argumentos dos dois `pw-loopback`: {voz, microfone}. */
    static QList<QStringList> loopbackArgs(const HfpNodes &nodes);

signals:
    void changed();

private:
    void poll();
    void startRouting(const HfpNodes &nodes);
    void stopRouting();
    void setState(const QString &s);

    Runner m_run;
    Starter m_start;
    Stopper m_stop;
    bool m_available = true;
    bool m_active = false;
    QString m_address;
    QString m_state = QStringLiteral("off");
    HfpNodes m_nodes;
    QList<int> m_processes;
    QTimer m_poll;
    int m_tries = 0;
};
