#include "app/MainWindow.h"
#include "app/Settings.h"
#include "app/SingleInstance.h"
#include "mupdf/MuContext.h"
#include "omarchy/Theme.h"
#include "render/RenderQueue.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QFileInfo>
#include <QAction>
#include <QIcon>
#include <QKeyEvent>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <QtDebug>

#include <cstring>

namespace {
QStringList toLocalPaths(const QStringList& args)
{
    QStringList out;
    for (const QString& a : args) {
        const QUrl url(a);
        out << QFileInfo(url.isLocalFile() ? url.toLocalFile() : a).absoluteFilePath();
    }
    return out;
}

QIcon appIcon()
{
    QIcon icon = QIcon::fromTheme(QStringLiteral(WADDLE_APP_ID));   // installed theme icon if present
    if (icon.isNull()) {
        for (int s : {16, 24, 32, 48, 64, 128, 256, 512})
            icon.addFile(QStringLiteral(":/icons/%1x%1/apps/" WADDLE_APP_ID ".png").arg(s), QSize(s, s));
    }
    return icon;
}

// `omarchy agent look app` sets these to see the app without a display: resize the window, press
// some keys, save a picture of what is in front, quit.
void lookAndQuit(MainWindow* w)
{
    const QStringList size = qEnvironmentVariable("OMARCHY_LOOK_SIZE").split(QLatin1Char('x'));
    if (size.size() == 2) w->resize(size[0].toInt(), size[1].toInt());
    const QStringList keys = qEnvironmentVariable("OMARCHY_LOOK_KEYS").split(QLatin1Char(' '), Qt::SkipEmptyParts);
    int at = 800;
    for (const QString& key : keys) {
        QTimer::singleShot(at, w, [w, sequence = QKeySequence(key)] {
            QWidget* front = QApplication::activePopupWidget();
            if (!front) front = QApplication::activeModalWidget();
            if (!front)
                for (QAction* a : w->actions())
                    if (a->isEnabled() && a->shortcuts().contains(sequence)) return a->trigger();
            if (!front) front = w;
            if (front->focusWidget()) front = front->focusWidget();
            const QKeyCombination k = sequence[0];
            const QString text = k.keyboardModifiers() & ~Qt::ShiftModifier ? QString() : QString(QChar(int(k.key()))).toLower();
            QKeyEvent press(QEvent::KeyPress, k.key(), k.keyboardModifiers(), text);
            QApplication::sendEvent(front, &press);
        });
        at += 300;
    }
    const int delay = qEnvironmentVariableIsSet("OMARCHY_LOOK_DELAY_MS")
                          ? qEnvironmentVariableIntValue("OMARCHY_LOOK_DELAY_MS") : 1500;
    QTimer::singleShot(at + delay, w, [w] {
        QWidget* front = QApplication::activePopupWidget();
        if (!front) front = QApplication::activeModalWidget();
        (front ? front->window() : w)->grab().save(qEnvironmentVariable("OMARCHY_LOOK_SCREENSHOT"));
        QCoreApplication::exit();   // also ends a dialog that is running
    });
}
}

int main(int argc, char** argv)
{
    // QApplication aborts with no display before seeing --help or --version.
    bool headlessInfo = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--") == 0) break;
        if (std::strcmp(argv[i], "-h") == 0 || std::strcmp(argv[i], "--help") == 0 ||
            std::strcmp(argv[i], "--help-all") == 0 || std::strcmp(argv[i], "-v") == 0 ||
            std::strcmp(argv[i], "--version") == 0) {
            headlessInfo = true;
            break;
        }
    }
    if (headlessInfo) {
        qputenv("QT_QPA_PLATFORM", "offscreen");
        qputenv("QT_QPA_PLATFORMTHEME", "generic");
    } else if (qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT") &&
               qEnvironmentVariable("QT_QPA_PLATFORM") == QLatin1String("offscreen")) {
        // `omarchy agent look app` isolates HOME for --theme captures, but inherits
        // QT_QPA_PLATFORMTHEME=qtengine and XDG_CONFIG_HOME from the user's session.
        qunsetenv("QT_QPA_PLATFORMTHEME");
        const QByteArray home = qgetenv("HOME");
        if (!home.isEmpty()) {
            const QByteArray expected = home + "/.config";
            if (qgetenv("XDG_CONFIG_HOME") != expected) qputenv("XDG_CONFIG_HOME", expected);
        }
    }

    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("Waddle"));
    QApplication::setOrganizationName(QStringLiteral("Waddle"));
    QApplication::setApplicationVersion(QStringLiteral(WADDLE_VERSION));
    // MUST match the .desktop file name: on Wayland this is the app_id, which
    // picks the taskbar icon and groups windows.
    QGuiApplication::setDesktopFileName(QStringLiteral(WADDLE_APP_ID));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Waddle — read, annotate and present PDF documents"));
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption newWindow(QStringLiteral("new-window"),
                                 QStringLiteral("Open in a new, independent window instead of a tab of the running one."));
    parser.addOption(newWindow);
    parser.addPositionalArgument(QStringLiteral("files"), QStringLiteral("Documents to open."), QStringLiteral("[files...]"));
    parser.process(app);
    const QStringList files = toLocalPaths(parser.positionalArguments());
    const bool looking = qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT");
    if (looking) QStandardPaths::setTestModeEnabled(true);   // not the user's settings
    const bool independent = parser.isSet(newWindow) || looking;

    qInfo() << "Platform:" << QGuiApplication::platformName();   // expect "wayland"

    if (!independent && SingleInstance::forwardToRunningInstance(files)) return 0;

    MainWindow::setSessionSavingEnabled(!independent);
    MuContext::init();
    RenderQueue::instance();   // create on the UI thread
    Settings::loadToolOptions();
    QApplication::setWindowIcon(appIcon());
    Theme theme;

    // A password prompt for a file opened below can take a while. Files that later launches send
    // in the meantime open after it.
    SingleInstance instance;
    bool started = false;
    QList<std::pair<QStringList, QByteArray>> early;
    QObject::connect(&instance, &SingleInstance::filesReceived, &app,
                     [&](const QStringList& paths, const QByteArray& token) {
                         if (started) MainWindow::openFromLauncher(paths, token);
                         else early.append({paths, token});
                     });
    if (!independent) instance.listen();

    auto* w = new MainWindow;
    w->show();
    if (files.isEmpty() && !independent && Settings::restoreSession())
        w->restoreSession();
    else
        w->openFiles(files);

    started = true;
    for (const auto& [paths, token] : early) MainWindow::openFromLauncher(paths, token);
    if (looking) lookAndQuit(w);

    return app.exec();
}
