#pragma once

#include <QColor>
#include <QFileSystemWatcher>
#include <QFont>
#include <QLocalSocket>
#include <QObject>
#include <QPalette>
#include <QProcess>
#include <QTemporaryDir>
#include <QTimer>

// What the interface is drawn with. Until a Theme applies Omarchy's, a neutral dark look.
struct ThemeLook {
    QColor background{0x16, 0x16, 0x1a};
    QColor darkBackground{0x11, 0x11, 0x14};
    QColor lighterBackground{0x23, 0x23, 0x29};
    QColor foreground{0xc8, 0xc8, 0xd0};
    QColor brightForeground{0xec, 0xec, 0xf1};
    QColor accent{0xff, 0xd6, 0x0a};
    QColor red{0xf7, 0x76, 0x8e};
    QColor yellow{0xe0, 0xaf, 0x68};
    bool light = false;
    int radius = 0;            // Hyprland's window rounding
    qreal textScale = 1.0;     // `omarchy display text size`, 1.0 at its default
    QString fontFamily;        // empty: the system's fixed-width font

    bool operator==(const ThemeLook&) const = default;

    QColor secondary() const;          // labels and hints: dimmer, still readable
    QColor accentForeground() const;   // black or white, whichever reads on the accent
    QColor line(int alpha = 41) const; // hairlines: the foreground, mostly see-through
    int px(qreal designPixels) const;  // a size drawn for the default text size
    int smallRadius() const;           // for buttons, fields and rows
};

// The look in use. UI thread only.
const ThemeLook& look();

// Follows the Omarchy theme, font, text size and window corners live, and applies them to the
// whole application: palette, style sheet, font and the colors of dark pages.
class Theme : public QObject {
    Q_OBJECT
public:
    // Tests pass their own directories, hyprctl and event socket. A test that passes only
    // directories never talks to Hyprland.
    struct Sources {
        QString state;    // ~/.local/state/omarchy/current
        QString config;   // ~/.config
        QString hyprctl;
        QString events;   // Hyprland's event socket
    };
    static Sources systemSources();

    explicit Theme(const Sources& sources = systemSources(), QObject* parent = nullptr);
    ~Theme() override;

    // The colors of a colors.toml over the defaults. False if it has none.
    static bool readColors(const QString& path, ThemeLook* look);
    // `[font] base-size` of an Omarchy shell.toml as a scale, or 0 if it doesn't set one.
    static qreal readTextScale(const QString& path);
    // Returns a scalable monospace family for `requested` (or fontconfig's "monospace" if empty).
    // Non-scalable bitmap fonts (e.g. Terminus .otb) fall back to a scalable monospace font.
    static QString resolveFontFamily(const QString& requested = {});

signals:
    void changed();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void reload();
    void rearm();
    void askRounding();
    void askFont();
    void apply(const ThemeLook& look);
    void keepLook();

    Sources m_sources;
    ThemeLook m_look;
    bool m_applied = false;
    QFont m_font;         // what the application has while the look is in place
    QPalette m_palette;
    QTimer m_keepLook;
    QTemporaryDir m_images;   // see omarchyStyleSheet
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
    QTimer m_swapRetry;
    int m_swapRetries = 0;
    QByteArray m_fontConfig;   // fonts.conf as last seen
    QProcess m_hyprctl;
    QTimer m_hyprctlTimeout;
    bool m_askAgain = false;
    QProcess m_fcMatch;
    QTimer m_fcMatchTimeout;
    bool m_askFontAgain = false;
    QLocalSocket m_events;
    QTimer m_reconnect;
};
