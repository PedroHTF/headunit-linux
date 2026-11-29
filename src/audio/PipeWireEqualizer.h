#pragma once

#include "audio/Equalizer.h"

#include <QJsonArray>
#include <QObject>
#include <QTimer>
#include <functional>

/**
 * Aplica o Equalizer de verdade no Linux com um filter-chain do PipeWire:
 *
 *   apps -> [sink virtual "Equalizador da central"] -> loudness grave -> 10 filtros de pico
 *        -> loudness agudo -> saída real (alto-falantes)
 *
 * - Gera o arquivo de configuração (filtros biquad embutidos do PipeWire) e sobe um processo
 *   `pipewire -c <arquivo>` só com esse filtro.
 * - Torna o sink do equalizador a saída padrão (`wpctl set-default`), para mídia, rádio e
 *   dongle passarem por ele.
 * - Cada mudança na tela vai ao vivo com `pw-cli set-param ... Props`, sem cortar o som.
 * - Balanço: volume de cada canal do sink. Fader (frente/trás) precisa de 4 canais: fica
 *   para o DSP da central.
 *
 * Sem PipeWire (Windows, PC sem pipewire/pw-cli), fica "unavailable" e só salva os valores.
 */
class PipeWireEqualizer : public QObject
{
    Q_OBJECT
    /** "unavailable", "starting", "active" ou "error". */
    Q_PROPERTY(QString state READ state NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)

public:
    using Runner = std::function<QByteArray(const QString &program, const QStringList &args)>;
    using Starter = std::function<bool(const QString &program, const QStringList &args)>;

    static constexpr const char *kNodeName = "headunit_eq";
    static constexpr double kLoudnessBassDb = 6.0;
    static constexpr double kLoudnessTrebleDb = 4.0;

    /** @param configDir onde gravar o headunit-eq.conf. */
    PipeWireEqualizer(Equalizer *eq, const QString &configDir, QObject *parent = nullptr);
    /** Para testes: comandos falsos. */
    PipeWireEqualizer(Equalizer *eq, const QString &configDir, Runner run, Starter start, QObject *parent = nullptr);
    ~PipeWireEqualizer() override;

    QString state() const { return m_state; }
    QString status() const;

    /** Sobe o filtro (se houver PipeWire). */
    void start();

    /** Texto do filter-chain com os valores atuais. */
    static QString configText(const Equalizer &eq);
    /** Lista "nome:Gain valor ..." para o Props do set-param. */
    static QString paramsPod(const Equalizer &eq);
    /** Volume de cada canal (esquerdo, direito) para o balanço -1..+1. */
    static QPair<double, double> balanceVolumes(double balance);
    /** Id do nó [name] no JSON do `pw-dump`, ou -1. */
    static int findNodeId(const QJsonArray &dump, const QString &name);

signals:
    void changed();

private:
    void init();
    void poll();
    void apply();
    void setState(const QString &s);
    QString configPath() const;

    Equalizer *m_eq;
    QString m_configDir;
    Runner m_run;
    Starter m_start;
    bool m_available = true;
    QString m_state = QStringLiteral("unavailable");
    int m_nodeId = -1;
    int m_tries = 0;
    QTimer m_poll;
    QTimer m_debounce;
    QObject *m_process = nullptr;
};
