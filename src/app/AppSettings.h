#pragma once

#include <QObject>
#include <QPair>
#include <QSettings>
#include <QSize>
#include <QStringList>
#include <QTimer>

/** Configurações do usuário, salvas entre execuções (registro no Windows, ~/.config no Linux). */
class AppSettings : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool videoWhileDriving READ videoWhileDriving WRITE setVideoWhileDriving NOTIFY changed)
    /** "auto", "light" ou "dark". */
    Q_PROPERTY(QString themeMode READ themeMode WRITE setThemeMode NOTIFY changed)
    Q_PROPERTY(bool highContrast READ highContrast WRITE setHighContrast NOTIFY changed)
    /** Tema escuro em uso agora (resolve o "auto"). */
    Q_PROPERTY(bool dark READ dark NOTIFY changed)

    // ---- Tela (Configurações > Tela) ----
    /** Resolução da janela: "1280x720" etc. ou "fullscreen" (a tela inteira, como na central). */
    Q_PROPERTY(QString resolution READ resolution WRITE setResolution NOTIFY changed)
    Q_PROPERTY(int screenWidth READ screenWidth NOTIFY changed)
    Q_PROPERTY(int screenHeight READ screenHeight NOTIFY changed)
    Q_PROPERTY(bool fullscreen READ fullscreen NOTIFY changed)
    /** Escala de toda a interface (1.0 = tamanho de projeto). */
    Q_PROPERTY(double uiScale READ uiScale WRITE setUiScale NOTIFY changed)
    /** Escala só dos textos. */
    Q_PROPERTY(double textScale READ textScale WRITE setTextScale NOTIFY changed)
    /** Margens em pixels, para telas com a borda escondida pela moldura. */
    Q_PROPERTY(int marginH READ marginH WRITE setMarginH NOTIFY changed)
    Q_PROPERTY(int marginV READ marginV WRITE setMarginV NOTIFY changed)
    /** Menu lateral do lado direito (motorista à direita ou gosto pessoal). */
    Q_PROPERTY(bool navOnRight READ navOnRight WRITE setNavOnRight NOTIFY changed)
    Q_PROPERTY(QStringList resolutions READ resolutions CONSTANT)

public:
    /** @param storage permite usar um arquivo próprio nos testes. */
    explicit AppSettings(QSettings *storage = nullptr, QObject *parent = nullptr);

    bool videoWhileDriving() const { return m_videoWhileDriving; }
    void setVideoWhileDriving(bool v);

    QString themeMode() const { return m_themeMode; }
    void setThemeMode(const QString &mode);
    bool highContrast() const { return m_highContrast; }
    void setHighContrast(bool v);
    bool dark() const;

    QString resolution() const { return m_resolution; }
    void setResolution(const QString &r);
    int screenWidth() const { return sizeOf(m_resolution).first; }
    int screenHeight() const { return sizeOf(m_resolution).second; }
    bool fullscreen() const { return m_resolution == u"fullscreen"; }
    double uiScale() const { return m_uiScale; }
    void setUiScale(double s);
    double textScale() const { return m_textScale; }
    void setTextScale(double s);
    int marginH() const { return m_marginH; }
    void setMarginH(int px);
    int marginV() const { return m_marginV; }
    void setMarginV(int px);
    bool navOnRight() const { return m_navOnRight; }
    void setNavOnRight(bool v);
    /** Volta toda a seção Tela ao padrão. */
    Q_INVOKABLE void resetScreen();

    static QStringList resolutions();
    /** Tela de referência do projeto (central H-Tech HT-9864CA). */
    static constexpr int kDefaultWidth = 1280, kDefaultHeight = 720;
    /** "1280x720" -> {1280, 720}; inválido ou "fullscreen" -> tamanho padrão. */
    static QPair<int, int> sizeOf(const QString &resolution);
    /** Aceita "1280x720" (ou "1280×720") entre 480x272 e 3840x2160, ou "fullscreen". Vazio se inválido. */
    static QString normalizeResolution(const QString &r);
    /**
     * Tamanho em pixels da área de vídeo da tela Projeção (pedido ao celular), descontando o
     * menu (96), a barra de status (40), a faixa de botões (64) e as margens. Sempre par.
     */
    static QSize projectionVideoSize(int screenW, int screenH, double uiScale, int marginH, int marginV);

    /** Muda a tela só nesta execução, sem salvar (capturas de tela). Vazio/0 = não muda. */
    void overrideScreen(const QString &resolution, double uiScale);

    /** Automático: escuro das 18h às 6h. Na central, o ideal é o sinal do farol (CAN). */
    static bool isNight(int hour) { return hour >= 18 || hour < 6; }

    /** Muda o tema só nesta execução, sem salvar (usado nas capturas de tela). */
    void overrideTheme(const QString &mode, bool highContrast);

signals:
    void changed();

private:
    QSettings *m_storage;
    QSettings m_default;
    bool m_videoWhileDriving = false;
    QString m_themeMode = QStringLiteral("auto");
    bool m_highContrast = false;
    bool m_persist = true;
    bool m_persistScreen = true;
    QString m_resolution = QStringLiteral("1280x720");
    double m_uiScale = 1.0;
    double m_textScale = 1.0;
    int m_marginH = 0, m_marginV = 0;
    bool m_navOnRight = false;
    void save(const QString &key, const QVariant &v, bool screen = false);
    QTimer m_clock; // reavalia o "auto" a cada minuto
};
