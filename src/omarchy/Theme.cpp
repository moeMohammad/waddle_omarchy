// Theme watching follows Omacut and Folio (MIT, David Heinemeier Hansson).
#include "Theme.h"

#include "omarchy/Style.h"
#include "render/RenderQueue.h"

#include <QApplication>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFontInfo>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPalette>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QStandardPaths>

#include <algorithm>
#include <cmath>
#include <dlfcn.h>

namespace {
constexpr int kBodyPixels = 13;             // Omarchy's own apps draw body text at this size
constexpr double kDefaultShellPixels = 12;  // `omarchy display text size` out of the box
constexpr int kProcessTimeoutMs = 500;
constexpr int kMaxSwapRetries = 10;

ThemeLook g_look;

// Reinitialize libfontconfig (already loaded by Qt6Gui) so fonts installed while Waddle is open
// become visible without restarting.
void reinitializeFontconfig()
{
    void* lib = dlopen("libfontconfig.so.1", RTLD_LAZY | RTLD_NOLOAD);
    if (!lib) return;
    using ReinitFn = int (*)();
    if (auto fn = reinterpret_cast<ReinitFn>(dlsym(lib, "FcInitReinitialize"))) fn();
    dlclose(lib);
}

double luminance(const QColor& c)
{
    const auto linear = [](double v) { return v <= .04045 ? v / 12.92 : std::pow((v + .055) / 1.055, 2.4); };
    return .2126 * linear(c.redF()) + .7152 * linear(c.greenF()) + .0722 * linear(c.blueF());
}

QColor mix(const QColor& a, const QColor& b, double t)
{
    return QColor(qRound(a.red() * (1 - t) + b.red() * t), qRound(a.green() * (1 - t) + b.green() * t),
                  qRound(a.blue() * (1 - t) + b.blue() * t));
}

QByteArray readAll(const QString& path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

QPalette paletteFor(const ThemeLook& l)
{
    QPalette p;
    const auto set = [&p](QPalette::ColorRole role, const QColor& c, const QColor& disabled) {
        p.setColor(QPalette::Active, role, c);
        p.setColor(QPalette::Inactive, role, c);
        p.setColor(QPalette::Disabled, role, disabled);
    };
    const QColor faded = mix(l.background, l.foreground, 0.4);
    set(QPalette::Window, l.background, l.background);
    set(QPalette::Base, l.background, l.background);
    set(QPalette::AlternateBase, l.lighterBackground, l.lighterBackground);
    set(QPalette::Button, l.lighterBackground, l.lighterBackground);
    set(QPalette::ToolTipBase, l.lighterBackground, l.lighterBackground);
    set(QPalette::WindowText, l.foreground, faded);
    set(QPalette::Text, l.foreground, faded);
    set(QPalette::ButtonText, l.foreground, faded);
    set(QPalette::ToolTipText, l.foreground, faded);
    set(QPalette::BrightText, l.brightForeground, faded);
    set(QPalette::PlaceholderText, l.secondary(), faded);
    set(QPalette::Highlight, l.accent, faded);
    set(QPalette::Accent, l.accent, faded);
    set(QPalette::HighlightedText, l.accentForeground(), l.background);
    set(QPalette::Link, l.accent, faded);
    set(QPalette::LinkVisited, l.accent, faded);
    // The bevels Fusion draws come out as hairlines.
    const QColor line = mix(l.background, l.foreground, 0.16);
    set(QPalette::Light, l.lighterBackground, l.lighterBackground);
    set(QPalette::Midlight, l.lighterBackground, l.lighterBackground);
    set(QPalette::Mid, line, line);
    set(QPalette::Dark, line, line);
    set(QPalette::Shadow, l.darkBackground, l.darkBackground);
    return p;
}
}

const ThemeLook& look() { return g_look; }

QColor ThemeLook::secondary() const { return mix(background, foreground, 0.68); }

QColor ThemeLook::accentForeground() const { return luminance(accent) > .179 ? QColor(Qt::black) : QColor(Qt::white); }

QColor ThemeLook::line(int alpha) const
{
    QColor c = foreground;
    c.setAlpha(alpha);
    return c;
}

int ThemeLook::px(qreal designPixels) const { return qRound(designPixels * textScale); }

int ThemeLook::smallRadius() const { return std::min(4, radius); }

Theme::Sources Theme::systemSources()
{
    Sources s;
    s.state = QDir::homePath() + QStringLiteral("/.local/state/omarchy/current");
    s.config = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (s.config.isEmpty()) s.config = QDir::homePath() + QStringLiteral("/.config");
    const QString hyprland = qEnvironmentVariable("HYPRLAND_INSTANCE_SIGNATURE");
    if (!hyprland.isEmpty()) {
        s.hyprctl = QStandardPaths::findExecutable(QStringLiteral("hyprctl"));
        s.events = QStringLiteral("%1/hypr/%2/.socket2.sock").arg(qEnvironmentVariable("XDG_RUNTIME_DIR"), hyprland);
    }
    return s;
}

QString Theme::resolveFontFamily(const QString& requested)
{
    QFont probe(requested.isEmpty() ? QStringLiteral("monospace") : requested);
    probe.setStyleHint(QFont::Monospace);
    const QString candidate = requested.isEmpty() ? QFontInfo(probe).family() : requested;
    if (!candidate.isEmpty() && QFontDatabase::isScalable(candidate)) return candidate;
    // Non-scalable bitmap fonts (e.g. Terminus .otb) render blank on Qt 6 raster surfaces.
    const QStringList all = QFontDatabase::families();
    for (const char* preferred : {"JetBrainsMono Nerd Font", "CaskaydiaMono Nerd Font", "Liberation Mono",
                                  "DejaVu Sans Mono", "Adwaita Mono"}) {
        const QString fam = QString::fromLatin1(preferred);
        if (all.contains(fam) && QFontDatabase::isScalable(fam)) return fam;
    }
    for (const QString& fam : all)
        if (QFontDatabase::isFixedPitch(fam) && QFontDatabase::isScalable(fam)) return fam;
    return QStringLiteral("monospace");
}

Theme::Theme(const Sources& sources, QObject* parent) : QObject(parent), m_sources(sources)
{
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(80);   // a theme switch replaces many files
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_debounce, qOverload<>(&QTimer::start));
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, &m_debounce, qOverload<>(&QTimer::start));
    connect(&m_debounce, &QTimer::timeout, this, &Theme::reload);

    m_swapRetry.setSingleShot(true);
    m_swapRetry.setInterval(80);
    connect(&m_swapRetry, &QTimer::timeout, this, &Theme::reload);

    // Themes and personal overrides can both set the rounding, so ask for the value in effect.
    m_hyprctlTimeout.setSingleShot(true);
    m_hyprctlTimeout.setInterval(kProcessTimeoutMs);
    connect(&m_hyprctlTimeout, &QTimer::timeout, &m_hyprctl, &QProcess::kill);
    connect(&m_hyprctl, &QProcess::errorOccurred, this, [this] {
        m_hyprctlTimeout.stop();
        if (m_hyprctl.state() == QProcess::NotRunning) m_askAgain = false;
    });
    connect(&m_hyprctl, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        m_hyprctlTimeout.stop();
        const auto value =
            QJsonDocument::fromJson(m_hyprctl.readAllStandardOutput()).object().value(QStringLiteral("int"));
        if (code == 0 && status == QProcess::NormalExit && value.toInt(-1) >= 0) {
            ThemeLook l = m_look;
            l.radius = value.toInt();
            apply(l);
        }
        if (std::exchange(m_askAgain, false)) askRounding();
    });
    // Hyprland says when it has read its config again, after a theme switch for one.
    connect(&m_events, &QLocalSocket::readyRead, this, [this] {
        bool reloaded = false;
        while (m_events.canReadLine()) reloaded |= m_events.readLine().startsWith("configreloaded>>");
        if (reloaded) askRounding();
    });
    connect(&m_events, &QLocalSocket::connected, this, [this] {
        m_reconnect.setInterval(1000);
        askRounding();   // a reload may have come between
    });
    m_reconnect.setSingleShot(true);
    m_reconnect.setInterval(1000);
    connect(&m_events, &QLocalSocket::disconnected, &m_reconnect, qOverload<>(&QTimer::start));
    connect(&m_events, &QLocalSocket::errorOccurred, &m_reconnect, qOverload<>(&QTimer::start));
    connect(&m_reconnect, &QTimer::timeout, this, [this] {
        m_reconnect.setInterval(std::min(m_reconnect.interval() * 2, 60000));
        m_events.abort();
        m_events.connectToServer(m_sources.events, QIODevice::ReadOnly);
    });

    // `omarchy font set` changes fontconfig's answer for "monospace". Qt read fontconfig when the
    // app started, so ask a fresh process.
    m_fcMatchTimeout.setSingleShot(true);
    m_fcMatchTimeout.setInterval(kProcessTimeoutMs);
    connect(&m_fcMatchTimeout, &QTimer::timeout, &m_fcMatch, &QProcess::kill);
    connect(&m_fcMatch, &QProcess::errorOccurred, this, [this] {
        m_fcMatchTimeout.stop();
        if (m_fcMatch.state() == QProcess::NotRunning) m_askFontAgain = false;
    });
    connect(&m_fcMatch, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        m_fcMatchTimeout.stop();
        if (code == 0 && status == QProcess::NormalExit) {
            const QString output = QString::fromUtf8(m_fcMatch.readAllStandardOutput()).trimmed();
            QString family = output.section(QLatin1Char('\t'), 0, 0).trimmed();
            const QString file = output.section(QLatin1Char('\t'), 1).trimmed();
            if (!family.isEmpty()) {
                if (!QFontDatabase::families().contains(family)) {
                    reinitializeFontconfig();
                    if (!file.isEmpty()) {
                        const int id = QFontDatabase::addApplicationFont(file);
                        const QStringList added = QFontDatabase::applicationFontFamilies(id);
                        if (!added.isEmpty() && !added.contains(family)) family = added.first();
                    }
                }
                ThemeLook l = m_look;
                l.fontFamily = resolveFontFamily(family);
                apply(l);
            }
        }
        if (std::exchange(m_askFontAgain, false)) askFont();
    });

    m_keepLook.setSingleShot(true);
    m_keepLook.setInterval(0);
    connect(&m_keepLook, &QTimer::timeout, this, &Theme::keepLook);

    m_fontConfig = readAll(m_sources.config + QStringLiteral("/fontconfig/fonts.conf"));
    reload();
    qApp->installEventFilter(this);
    askRounding();
    askFont();
    if (!m_sources.events.isEmpty()) m_events.connectToServer(m_sources.events, QIODevice::ReadOnly);
}

Theme::~Theme()
{
    m_hyprctlTimeout.stop();
    m_fcMatchTimeout.stop();
    m_swapRetry.stop();
    // Nothing may reconnect or ask again while the members go.
    for (QObject* o : {static_cast<QObject*>(&m_events), static_cast<QObject*>(&m_hyprctl),
                       static_cast<QObject*>(&m_fcMatch)})
        o->disconnect(this);
    m_events.disconnect();
    for (QProcess* p : {&m_hyprctl, &m_fcMatch}) {
        if (p->state() == QProcess::NotRunning) continue;
        p->kill();
        p->waitForFinished(1000);
    }
}

void Theme::askRounding()
{
    if (m_sources.hyprctl.isEmpty()) return;
    if (m_hyprctl.state() != QProcess::NotRunning) {
        m_askAgain = true;   // the running one may have read the old value
        return;
    }
    m_hyprctl.start(m_sources.hyprctl,
                    {QStringLiteral("-j"), QStringLiteral("getoption"), QStringLiteral("decoration:rounding")});
    m_hyprctlTimeout.start();
}

void Theme::askFont()
{
    if (m_fcMatch.state() != QProcess::NotRunning) {
        m_askFontAgain = true;
        return;
    }
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    if (!m_sources.config.isEmpty()) env.insert(QStringLiteral("XDG_CONFIG_HOME"), m_sources.config);
    m_fcMatch.setProcessEnvironment(env);
    m_fcMatch.start(QStringLiteral("fc-match"),
                    {QStringLiteral("-f"), QStringLiteral("%{family[0]}\t%{file}"),
                     QStringLiteral("monospace:scalable=true")});
    m_fcMatchTimeout.start();
}

bool Theme::readColors(const QString& path, ThemeLook* look)
{
    QHash<QString, QString> values;
    // Values may be quoted or bare, and followed by a comment. Trim each line so CRLF works too.
    static const QRegularExpression entry(
        QStringLiteral("^([A-Za-z0-9_-]+)\\s*=\\s*([\"']?)(#[0-9a-fA-F]{6}|light|dark)\\2\\s*(#.*)?$"));
    for (const QByteArray& rawLine : readAll(path).split('\n')) {
        const auto m = entry.match(QString::fromUtf8(rawLine).trimmed());
        if (m.hasMatch()) values.insert(m.captured(1), m.captured(3));
    }
    // Older and hand-made themes have fewer colors, or the terminal's names for them.
    const auto color = [&](std::initializer_list<const char*> names) {
        for (const char* n : names)
            if (const QColor c(values.value(QLatin1String(n))); c.isValid()) return c;
        return QColor();
    };
    const QColor bg = color({"background", "bg", "color0"});
    const QColor fg = color({"foreground", "fg", "color7"});
    if (!bg.isValid() || !fg.isValid()) return false;
    const auto or_ = [](const QColor& c, const QColor& fallback) { return c.isValid() ? c : fallback; };
    look->background = bg;
    look->foreground = fg;
    look->darkBackground = or_(color({"dark_background", "dark_bg"}), mix(bg, QColor(Qt::black), 0.25));
    look->lighterBackground = or_(color({"lighter_background", "lighter_bg"}), bg);
    if (std::abs(luminance(look->lighterBackground) - luminance(bg)) < 0.004) look->lighterBackground = mix(bg, fg, 0.08);
    look->brightForeground = or_(color({"bright_foreground", "bright_fg", "color15"}), fg);
    look->accent = or_(color({"accent", "blue", "color4"}), fg);
    look->red = or_(color({"red", "color1"}), look->red);
    look->yellow = or_(color({"yellow", "color3"}), look->yellow);
    const QString mode = values.value(QStringLiteral("mode"), values.value(QStringLiteral("theme_type")));
    look->light = mode.isEmpty() ? QFileInfo::exists(QFileInfo(path).absolutePath() + QStringLiteral("/light.mode")) ||
                                       bg.red() + bg.green() + bg.blue() > 382
                                 : mode == QLatin1String("light");
    return true;
}

qreal Theme::readTextScale(const QString& path)
{
    bool inFont = false;
    for (QByteArray line : readAll(path).split('\n')) {
        if (const qsizetype comment = line.indexOf('#'); comment >= 0) line.truncate(comment);
        line = line.trimmed();
        if (line.startsWith('[')) {
            inFont = line == "[font]";
            continue;
        }
        const qsizetype eq = line.indexOf('=');
        if (!inFont || eq < 0 || line.left(eq).trimmed() != "base-size") continue;
        const double pixels = line.mid(eq + 1).trimmed().toDouble();
        return pixels > 0 ? std::clamp(pixels / kDefaultShellPixels, 0.75, 2.0) : 0;
    }
    return 0;
}

// A theme switch replaces files and symlinks, which ends their watches. Watching the nearest
// folder that exists (and its parent) also catches files created later or `current` being replaced.
void Theme::rearm()
{
    const QStringList old = m_watcher.files() + m_watcher.directories();
    if (!old.isEmpty()) m_watcher.removePaths(old);
    QStringList paths;
    const auto watchWithAncestors = [&](const QString& target) {
        if (QFileInfo::exists(target)) paths << target;
        QString dir = QFileInfo(target).path();
        while (!QFileInfo::exists(dir) && dir != QFileInfo(dir).path()) dir = QFileInfo(dir).path();
        if (QFileInfo::exists(dir)) {
            paths << dir;
            const QString parent = QFileInfo(dir).absolutePath();
            if (QFileInfo::exists(parent)) paths << parent;
        }
    };
    for (const QString& file :
         {m_sources.state + QStringLiteral("/theme/colors.toml"), m_sources.state + QStringLiteral("/theme/shell.toml"),
          m_sources.config + QStringLiteral("/omarchy/shell.toml"),
          m_sources.config + QStringLiteral("/fontconfig/fonts.conf")}) {
        watchWithAncestors(file);
    }
    watchWithAncestors(m_sources.state);   // where `theme` is swapped and `current` itself lives
    paths.removeAll(QString());
    paths.removeDuplicates();
    if (!paths.isEmpty()) m_watcher.addPaths(paths);
}

void Theme::reload()
{
    rearm();
    const QString colorsPath = m_sources.state + QStringLiteral("/theme/colors.toml");
    const QString nextThemePath = m_sources.state + QStringLiteral("/next-theme");
    ThemeLook l;
    const bool hasColors = readColors(colorsPath, &l);
    if (!hasColors && m_applied && QFileInfo::exists(nextThemePath)) {
        // omarchy-theme-set deletes `theme/` right before moving `next-theme/` into place.
        // Hold the active palette briefly instead of flashing the dark fallback.
        if (m_swapRetries < kMaxSwapRetries) {
            ++m_swapRetries;
            m_swapRetry.start();
            return;
        }
    }
    m_swapRetries = 0;
    m_swapRetry.stop();

    l.radius = m_look.radius;
    l.fontFamily = m_look.fontFamily.isEmpty() ? resolveFontFamily() : m_look.fontFamily;
    // The user's own text size wins over the theme's.
    for (const QString& file : {m_sources.config + QStringLiteral("/omarchy/shell.toml"),
                                m_sources.state + QStringLiteral("/theme/shell.toml")}) {
        if (const qreal scale = readTextScale(file); scale > 0) {
            l.textScale = scale;
            break;
        }
    }
    const QByteArray fonts = readAll(m_sources.config + QStringLiteral("/fontconfig/fonts.conf"));
    if (fonts != m_fontConfig) {
        m_fontConfig = fonts;
        askFont();
    }
    apply(l);
}

void Theme::apply(const ThemeLook& l)
{
    if (m_applied && l == m_look) return;
    m_look = g_look = l;
    if (!m_applied) QApplication::setStyle(new OmarchyStyle);
    m_applied = true;

    // Dark pages stay dark in a light theme, which has the darker color as its text.
    // Before the palette: that is what makes the views render again.
    const bool swap = luminance(l.background) > luminance(l.foreground);
    RenderQueue::setDarkColors(swap ? l.foreground : l.background, swap ? l.background : l.foreground);

    QFont font(resolveFontFamily(l.fontFamily));
    font.setStyleHint(QFont::Monospace);
    font.setStyleStrategy(QFont::PreferOutline);
    font.setPixelSize(l.px(kBodyPixels));
    QApplication::setFont(font);
    QApplication::setPalette(paletteFor(l));
    m_font = QApplication::font();
    m_palette = QApplication::palette();
    qApp->setStyleSheet(omarchyStyleSheet(l, m_images.path()));
    emit changed();
}

// Omarchy's Qt platform theme sets its own font and palette once the app runs, and again after a
// theme switch.
bool Theme::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == qApp &&
        (event->type() == QEvent::ApplicationFontChange || event->type() == QEvent::ApplicationPaletteChange))
        m_keepLook.start();
    return QObject::eventFilter(watched, event);
}

void Theme::keepLook()
{
    if (QApplication::font() != m_font) QApplication::setFont(m_font);
    if (QApplication::palette() != m_palette) QApplication::setPalette(m_palette);
}
