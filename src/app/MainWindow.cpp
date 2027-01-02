#include "MainWindow.h"

#include "app/AboutDialog.h"
#include "app/HelpOverlay.h"
#include "app/PreferencesDialog.h"
#include "app/StartPage.h"
#include "mupdf/Document.h"
#include "omarchy/Icons.h"
#include "omarchy/Theme.h"
#include "present/PresentationWindow.h"
#include "tools/AnnotationController.h"
#include "tools/TextBoxEditor.h"
#include "view/DocumentTab.h"
#include "view/DocumentView.h"

#include <QActionGroup>
#include <QApplication>
#include <QCloseEvent>
#include <QColorDialog>
#include <QComboBox>
#include <QCompleter>
#include <QDoubleSpinBox>
#include <QDragEnterEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QPainter>
#include <QScreen>
#include <QShortcut>
#include <QShowEvent>
#include <QSpacerItem>
#include <QStackedWidget>
#include <QTabWidget>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWindow>

#include <algorithm>

namespace {
QList<MainWindow*> g_windows;
bool g_saveSessions = true;
bool g_quitting = false;   // Quit already asked about unsaved work and saved the session

// Below these widths (at the default text size) the tools fold into one button, tool
// options fold away, and the zoom box goes. Half a laptop screen is a common size in a
// tiling window manager.
constexpr int kAllToolsWidth = 860;
constexpr int kZoomWithToolsWidth = 640;
constexpr int kToolOptionsWidth = 500;
constexpr int kZoomBoxWidth = 460;
constexpr int kPresentButtonWidth = 360;

// Reports a small minimum width so tiling or resizing to half a screen is never blocked by
// controls that layoutHeader() is about to fold away.
class HeaderFrame : public QFrame {
public:
    using QFrame::QFrame;
    QSize minimumSizeHint() const override
    {
        return {look().px(320), QFrame::minimumSizeHint().height()};
    }
};

// A label that shortens its text instead of forcing the window to be wide enough for it.
class ElidedLabel : public QLabel {
public:
    using QLabel::QLabel;
    QSize minimumSizeHint() const override { return {0, QLabel::minimumSizeHint().height()}; }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setPen(palette().color(foregroundRole()));
        p.drawText(contentsRect(), int(Qt::AlignLeft | Qt::AlignVCenter),
                   fontMetrics().elidedText(text(), Qt::ElideMiddle, contentsRect().width()));
    }
};

// Tab and menu texts use & to mark a shortcut letter.
QString escapeAmpersands(QString text) { return text.replace(QLatin1String("&"), QLatin1String("&&")); }

const char* kOpenFilter = QT_TRANSLATE_NOOP("MainWindow",
    "Documents (*.pdf *.epub *.xps *.oxps *.cbz *.fb2 *.mobi *.svg);;PDF documents (*.pdf);;All files (*)");
}

QList<MainWindow*> MainWindow::windows() { return g_windows; }

MainWindow::MainWindow()
{
    g_windows.append(this);
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(QStringLiteral("Waddle"));
    setAcceptDrops(true);

    m_tabs = new QTabWidget(this);
    m_tabs->setTabsClosable(true);
    m_tabs->setMovable(true);
    m_tabs->setDocumentMode(true);
    m_tabs->setElideMode(Qt::ElideMiddle);
    m_tabs->setTabBarAutoHide(true);   // the header names a single document
    m_start = new StartPage(this);
    connect(m_start, &StartPage::openRequested, this, &MainWindow::openDialog);
    connect(m_start, &StartPage::fileActivated, this, [this](const QString& path) { openFile(path); });
    m_pages = new QStackedWidget(this);
    m_pages->addWidget(m_start);
    m_pages->addWidget(m_tabs);

    createActions();
    createMenus();

    auto* central = new QWidget(this);
    auto* layout = new QVBoxLayout(central);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(createHeader());
    layout->addWidget(m_pages, 1);
    setCentralWidget(central);

    m_toast = new QLabel(this);
    m_toast->setObjectName(QStringLiteral("toast"));
    m_toast->setTextFormat(Qt::PlainText);
    m_toast->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_toast->hide();
    m_toastTimer = new QTimer(this);
    m_toastTimer->setSingleShot(true);
    connect(m_toastTimer, &QTimer::timeout, m_toast, &QWidget::hide);

    connect(m_tabs, &QTabWidget::tabCloseRequested, this, [this](int i) { closeTab(i); });
    connect(m_tabs, &QTabWidget::currentChanged, this, &MainWindow::onCurrentTabChanged);

    if (!restoreGeometry(Settings::windowGeometry())) resize(1200, 900);
    updateActions();
    updateColorButton();
}

MainWindow::~MainWindow()
{
    g_windows.removeAll(this);
}

// ---------------------------------------------------------------- actions & menus

void MainWindow::createActions()
{
    // `icon` is only for actions with a button in the header. Omarchy's menus have no icons.
    auto make = [this](const QString& text, const char* icon, const QKeySequence& key, auto slot) {
        auto* a = new QAction(text, this);
        if (icon) a->setIcon(omarchyIcon(icon));
        a->setIconVisibleInMenu(false);
        a->setShortcut(key);
        connect(a, &QAction::triggered, this, slot);
        addAction(a);
        return a;
    };
    auto withView = [this](auto fn) {
        return [this, fn] {
            if (auto* t = currentTab()) fn(t->view());
        };
    };

    m_open = make(tr("&Open…"), nullptr, QKeySequence::Open, &MainWindow::openDialog);
    m_save = make(tr("&Save"), "save", QKeySequence::Save, [this] {
        if (auto* t = currentTab()) t->save();
    });
    m_saveAs = make(tr("Save &As…"), nullptr, QKeySequence::SaveAs, [this] {
        if (auto* t = currentTab()) {
            t->saveAs();
            updateTabTitle(t);
        }
    });
    m_closeTabAct = make(tr("&Close Tab"), nullptr, QKeySequence(Qt::CTRL | Qt::Key_W),
                         [this] { closeTab(m_tabs->currentIndex()); });
    m_reopenAct = make(tr("&Reopen Closed Tab"), nullptr,
                       QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_T), &MainWindow::reopenClosedTab);
    m_exportAnnots = make(tr("&Export Annotations…"), nullptr, QKeySequence(), [this] {
        if (auto* t = currentTab()) t->exportAnnotations();
    });
    m_print = make(tr("&Print…"), nullptr, QKeySequence::Print, [this] {
        if (auto* t = currentTab()) t->print();
    });
    m_quit = make(tr("&Quit"), nullptr, QKeySequence(), [] { quitAll(); });
    m_quit->setShortcuts({QKeySequence(Qt::CTRL | Qt::Key_Q), QKeySequence(Qt::Key_Q)});

    m_undo = make(tr("&Undo"), nullptr, QKeySequence::Undo, [this] {
        if (auto* t = currentTab()) {
            t->view()->annotations()->commitTextBox();   // undoing would change the box under the editor
            t->document()->undo();
        }
    });
    m_redo = make(tr("&Redo"), nullptr, QKeySequence(), [this] {
        if (auto* t = currentTab()) {
            t->view()->annotations()->commitTextBox();
            t->document()->redo();
        }
    });
    m_redo->setShortcuts({QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Z), QKeySequence(Qt::CTRL | Qt::Key_Y)});
    m_copy = make(tr("&Copy"), nullptr, QKeySequence::Copy, withView([](DocumentView* v) { v->copySelection(); }));
    m_selectAll = make(tr("Select &All Text on Page"), nullptr, QKeySequence::SelectAll,
                       withView([](DocumentView* v) { v->selectAll(); }));
    m_find = make(tr("&Find…"), "search", QKeySequence::Find, [this] {
        if (auto* t = currentTab()) t->showSearch();
    });
    m_find->setShortcuts({QKeySequence(Qt::CTRL | Qt::Key_F), QKeySequence(Qt::Key_Slash)});
    m_findNext = make(tr("Find &Next"), nullptr, QKeySequence(Qt::Key_F3), [this] {
        if (auto* t = currentTab()) t->findNext();
    });
    m_findPrev = make(tr("Find &Previous"), nullptr, QKeySequence(Qt::SHIFT | Qt::Key_F3), [this] {
        if (auto* t = currentTab()) t->findPrevious();
    });
    m_deleteAnnot = make(tr("&Delete Annotation"), nullptr, QKeySequence(),
                         withView([](DocumentView* v) { v->annotations()->deleteSelected(); }));

    m_zoomIn = make(tr("Zoom &In"), nullptr, QKeySequence(),
                    withView([](DocumentView* v) { v->zoomIn(); }));
    // Not QKeySequence::ZoomIn as well: that is Ctrl++ again, and a doubled shortcut never triggers.
    m_zoomIn->setShortcuts({QKeySequence(Qt::CTRL | Qt::Key_Equal), QKeySequence(Qt::CTRL | Qt::Key_Plus)});
    m_zoomOut = make(tr("Zoom &Out"), nullptr, QKeySequence(Qt::CTRL | Qt::Key_Minus),
                     withView([](DocumentView* v) { v->zoomOut(); }));
    m_zoomReset = make(tr("&Actual Size"), nullptr, QKeySequence(Qt::CTRL | Qt::Key_0),
                       withView([](DocumentView* v) { v->setZoom(1.0); }));
    m_fitWidth = make(tr("Fit &Width"), nullptr, QKeySequence(Qt::CTRL | Qt::Key_1),
                      withView([](DocumentView* v) { v->setZoomMode(DocumentView::ZoomMode::FitWidth); }));
    m_fitPage = make(tr("Fit &Page"), nullptr, QKeySequence(Qt::CTRL | Qt::Key_2),
                     withView([](DocumentView* v) { v->setZoomMode(DocumentView::ZoomMode::FitPage); }));
    m_rotateCw = make(tr("Rotate &Right"), nullptr, QKeySequence(Qt::CTRL | Qt::Key_R),
                      withView([](DocumentView* v) { v->rotateBy(90); }));
    m_rotateCcw = make(tr("Rotate &Left"), nullptr,
                       QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_R), withView([](DocumentView* v) { v->rotateBy(-90); }));
    m_dark = make(tr("&Dark Pages"), nullptr, QKeySequence(Qt::CTRL | Qt::Key_D),
                  [this](bool on) {
                      Settings::setDarkMode(on);
                      for (MainWindow* w : g_windows) {
                          w->m_dark->setChecked(on);
                          for (int i = 0; i < w->m_tabs->count(); ++i) w->tabAt(i)->view()->setDarkMode(on);
                      }
                  });
    m_dark->setCheckable(true);
    m_dark->setChecked(Settings::darkMode());
    m_sidebar = make(tr("Show &Sidebar"), "sidebar",
                     QKeySequence(Qt::Key_F4), [this](bool on) {
                         if (auto* t = currentTab()) t->setSidebarVisible(on);
                     });
    m_sidebar->setCheckable(true);
    m_sidebar->setChecked(true);
    m_fullScreen = make(tr("&Full Screen"), nullptr, QKeySequence(Qt::Key_F11), &MainWindow::toggleFullScreen);
    m_fullScreen->setCheckable(true);
    m_presentStart = make(tr("&Present from Start"), "present",
                          QKeySequence(Qt::Key_F5), [this] { startPresentation(false); });
    m_presentCurrent = make(tr("Present from &Current Page"), nullptr,
                            QKeySequence(Qt::SHIFT | Qt::Key_F5), [this] { startPresentation(true); });

    m_twoPage = make(tr("&Two Pages"), nullptr, QKeySequence(Qt::CTRL | Qt::Key_3), [this](bool on) {
        if (auto* t = currentTab()) t->view()->setTwoPage(on);
    });
    m_twoPage->setCheckable(true);

    m_goTo = make(tr("&Go to Page…"), nullptr, QKeySequence(Qt::CTRL | Qt::Key_G), [this] {
        m_pageEdit->setFocus();
        m_pageEdit->selectAll();
    });
    m_goBack = make(tr("&Back"), nullptr, QKeySequence(Qt::ALT | Qt::Key_Left),
                    withView([](DocumentView* v) { v->goBack(); }));
    m_goForward = make(tr("&Forward"), nullptr, QKeySequence(Qt::ALT | Qt::Key_Right),
                       withView([](DocumentView* v) { v->goForward(); }));
    m_bookmark = make(tr("Toggle &Bookmark"), nullptr, QKeySequence(Qt::CTRL | Qt::Key_B), [this] {
        if (auto* t = currentTab()) t->toggleBookmark();
    });
    m_nextPage = make(tr("&Next Page"), nullptr, QKeySequence(), withView([](DocumentView* v) { v->nextPage(); }));
    m_prevPage = make(tr("&Previous Page"), nullptr, QKeySequence(),
                      withView([](DocumentView* v) { v->previousPage(); }));
    m_firstPage = make(tr("&First Page"), nullptr, QKeySequence(Qt::CTRL | Qt::Key_Home),
                       withView([](DocumentView* v) { v->jumpToPage(0); }));
    m_lastPage = make(tr("&Last Page"), nullptr, QKeySequence(Qt::CTRL | Qt::Key_End),
                      withView([](DocumentView* v) { v->jumpToPage(v->document()->pageCount() - 1); }));
    m_nextTab = make(tr("Next &Tab"), nullptr, QKeySequence(), [this] {
        if (m_tabs->count()) m_tabs->setCurrentIndex((m_tabs->currentIndex() + 1) % m_tabs->count());
    });
    m_nextTab->setShortcuts({QKeySequence(Qt::CTRL | Qt::Key_Tab), QKeySequence(Qt::CTRL | Qt::Key_PageDown)});
    m_prevTab = make(tr("Previous T&ab"), nullptr, QKeySequence(), [this] {
        if (m_tabs->count()) m_tabs->setCurrentIndex((m_tabs->currentIndex() - 1 + m_tabs->count()) % m_tabs->count());
    });
    m_prevTab->setShortcuts({QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Tab), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Backtab),
                             QKeySequence(Qt::CTRL | Qt::Key_PageUp)});
    for (int i = 1; i <= 9; ++i) {
        auto* a = new QAction(this);
        a->setShortcut(QKeySequence(Qt::ALT | Qt::Key(Qt::Key_0 + i)));
        connect(a, &QAction::triggered, this, [this, i] { m_tabs->setCurrentIndex(i - 1); });
        addAction(a);
    }

    m_preferences = make(tr("&Preferences…"), nullptr, QKeySequence(Qt::CTRL | Qt::Key_Comma),
                         &MainWindow::showPreferences);
    m_shortcuts = make(tr("&Keyboard Shortcuts"), nullptr, QKeySequence(), &MainWindow::showShortcuts);
    m_shortcuts->setShortcuts({QKeySequence(Qt::Key_Question), QKeySequence(Qt::Key_F1)});
    m_about = make(tr("&About Waddle"), nullptr, QKeySequence(), &MainWindow::showAbout);

    // Tools
    m_toolGroup = new QActionGroup(this);
    struct ToolDef {
        ToolMode mode;
        QString text;
        const char* icon;
        Qt::Key key;
    };
    const ToolDef tools[] = {
        {ToolMode::Browse, tr("&Hand (Pan)"), "hand", Qt::Key_unknown},
        {ToolMode::Select, tr("&Select"), "select", Qt::Key_S},
        {ToolMode::Highlight, tr("&Highlight"), "highlight", Qt::Key_H},
        {ToolMode::Underline, tr("&Underline"), "underline", Qt::Key_U},
        {ToolMode::StrikeOut, tr("S&trike Out"), "strike", Qt::Key_K},
        {ToolMode::Note, tr("&Note"), "note", Qt::Key_N},
        {ToolMode::FreeText, tr("&Text Box"), "text", Qt::Key_T},
        {ToolMode::Pen, tr("&Pen"), "pen", Qt::Key_P},
        {ToolMode::Eraser, tr("&Eraser"), "eraser", Qt::Key_E},
    };
    for (const ToolDef& d : tools) {
        auto* a = new QAction(omarchyIcon(d.icon), d.text, this);
        a->setIconVisibleInMenu(false);
        a->setCheckable(true);
        if (d.key != Qt::Key_unknown) {
            a->setShortcut(QKeySequence(d.key));
            a->setToolTip(QStringLiteral("%1 (%2)").arg(QString(d.text).remove('&'), QKeySequence(d.key).toString()));
        }
        a->setData(int(d.mode));
        m_toolGroup->addAction(a);
        m_toolActions.insert(int(d.mode), a);
        addAction(a);
        const ToolMode mode = d.mode;
        connect(a, &QAction::triggered, this, [this, mode] { setTool(mode); });
    }
    m_toolActions.value(int(ToolMode::Select))->setChecked(true);
}

void MainWindow::createMenus()
{
    m_menu = new QMenu(this);
    QMenu* file = m_menu->addMenu(tr("&File"));
    file->addAction(m_open);
    m_recentMenu = file->addMenu(tr("Open &Recent"));
    m_recentMenu->setToolTipsVisible(true);   // the full path
    connect(m_recentMenu, &QMenu::aboutToShow, this, &MainWindow::updateRecentMenu);
    file->addSeparator();
    file->addAction(m_save);
    file->addAction(m_saveAs);
    file->addSeparator();
    file->addAction(m_closeTabAct);
    file->addAction(m_reopenAct);
    file->addSeparator();
    file->addAction(m_exportAnnots);
    file->addAction(m_print);
    file->addSeparator();
    file->addAction(m_quit);

    QMenu* edit = m_menu->addMenu(tr("&Edit"));
    edit->addAction(m_undo);
    edit->addAction(m_redo);
    edit->addSeparator();
    edit->addAction(m_copy);
    edit->addAction(m_selectAll);
    edit->addAction(m_deleteAnnot);
    edit->addSeparator();
    edit->addAction(m_find);
    edit->addAction(m_findNext);
    edit->addAction(m_findPrev);
    edit->addSeparator();
    edit->addAction(m_preferences);

    QMenu* view = m_menu->addMenu(tr("&View"));
    view->addAction(m_zoomIn);
    view->addAction(m_zoomOut);
    view->addAction(m_zoomReset);
    view->addAction(m_fitWidth);
    view->addAction(m_fitPage);
    view->addAction(m_twoPage);
    view->addSeparator();
    view->addAction(m_rotateCw);
    view->addAction(m_rotateCcw);
    view->addSeparator();
    view->addAction(m_dark);
    view->addAction(m_sidebar);
    view->addAction(m_fullScreen);
    view->addSeparator();
    view->addAction(m_presentStart);
    view->addAction(m_presentCurrent);

    QMenu* go = m_menu->addMenu(tr("&Go"));
    go->addAction(m_goBack);
    go->addAction(m_goForward);
    go->addSeparator();
    go->addAction(m_goTo);
    go->addAction(m_bookmark);
    go->addSeparator();
    go->addAction(m_prevPage);
    go->addAction(m_nextPage);
    go->addAction(m_firstPage);
    go->addAction(m_lastPage);
    go->addSeparator();
    go->addAction(m_prevTab);
    go->addAction(m_nextTab);

    QMenu* tools = m_menu->addMenu(tr("&Tools"));
    for (QAction* a : m_toolGroup->actions()) tools->addAction(a);
    tools->addSeparator();
    tools->addAction(tr("Annotation &Color…"), this, &MainWindow::chooseToolColor);

    QMenu* help = m_menu->addMenu(tr("&Help"));
    help->addAction(m_shortcuts);
    help->addAction(m_about);
}

QWidget* MainWindow::createHeader()
{
    auto* header = new HeaderFrame(this);
    header->setObjectName(QStringLiteral("header"));
    auto* headerLayout = new QVBoxLayout(header);
    headerLayout->setContentsMargins(0, 0, 0, 0);
    headerLayout->setSpacing(0);

    auto* primary = new QWidget(header);
    auto* row = new QHBoxLayout(primary);
    m_headerLayout = row;
    auto addGap = [this, row] {
        auto* sp = new QSpacerItem(look().px(6), 0, QSizePolicy::Fixed, QSizePolicy::Minimum);
        m_headerSpacers.append(sp);
        row->addSpacerItem(sp);
    };
    auto button = [this, primary](QAction* action) {
        auto* b = new QToolButton(primary);
        b->setDefaultAction(action);
        b->setToolButtonStyle(Qt::ToolButtonIconOnly);
        b->setFocusPolicy(Qt::NoFocus);
        m_iconButtons.append(b);
        return b;
    };
    auto line = [](QWidget* parent, int heightPx) {
        auto* l = new QWidget(parent);
        l->setObjectName(QStringLiteral("headerLine"));
        l->setAttribute(Qt::WA_StyledBackground);
        l->setFixedSize(1, look().px(heightPx));
        return l;
    };

    m_sidebarButton = button(m_sidebar);
    row->addWidget(m_sidebarButton);
    addGap();
    m_title = new ElidedLabel(QStringLiteral("Waddle"), primary);
    m_title->setObjectName(QStringLiteral("title"));
    m_title->setTextFormat(Qt::PlainText);
    row->addWidget(m_title, 1);
    m_readOnly = new QLabel(tr("Read-only"), primary);
    m_readOnly->setObjectName(QStringLiteral("dim"));
    m_readOnly->setToolTip(tr("Only PDF documents can be annotated and saved"));
    row->addWidget(m_readOnly);
    m_saveButton = button(m_save);   // there only while something is unsaved
    row->addWidget(m_saveButton);
    addGap();

    m_pageEdit = new QLineEdit(primary);
    m_pageEdit->setObjectName(QStringLiteral("pageEdit"));
    m_pageEdit->setAlignment(Qt::AlignRight);
    m_pageEdit->setToolTip(tr("Current page (Ctrl+G)"));
    connect(m_pageEdit, &QLineEdit::returnPressed, this, [this] {
        if (auto* t = currentTab()) {
            const int page = t->document()->pageForLabel(m_pageEdit->text());
            if (page >= 0) t->view()->jumpToPage(page);
            t->view()->setFocus();
            updatePageWidgets();
        }
    });
    // Escape goes back to the page, here and in the zoom box.
    auto leave = [this](QWidget* field) {
        auto* esc = new QShortcut(QKeySequence(Qt::Key_Escape), field, nullptr, nullptr, Qt::WidgetWithChildrenShortcut);
        connect(esc, &QShortcut::activated, this, [this] {
            if (auto* t = currentTab()) t->view()->setFocus();
            updatePageWidgets();
            updateZoomWidgets();
        });
    };
    leave(m_pageEdit);
    m_pageCount = new QLabel(primary);
    m_pageCount->setObjectName(QStringLiteral("dim"));

    m_zoomBox = new QComboBox(primary);
    m_zoomBox->setObjectName(QStringLiteral("zoomBox"));
    m_zoomBox->setEditable(true);
    m_zoomBox->setInsertPolicy(QComboBox::NoInsert);
    m_zoomBox->addItem(tr("Fit Width"), -1);
    m_zoomBox->addItem(tr("Fit Page"), -2);
    for (int z : {50, 75, 100, 125, 150, 200, 300, 400}) m_zoomBox->addItem(QStringLiteral("%1%").arg(z));
    // Complete only the names. Qt's own completer also turns a typed 20 into 200%.
    auto* completer = new QCompleter({tr("Fit Width"), tr("Fit Page")}, m_zoomBox);
    completer->setCompletionMode(QCompleter::InlineCompletion);
    completer->setCaseSensitivity(Qt::CaseInsensitive);
    m_zoomBox->setCompleter(completer);
    m_zoomBox->setToolTip(tr("Zoom"));
    auto applyZoom = [this] {
        auto* t = currentTab();
        if (!t) return;
        const QString text = m_zoomBox->currentText();
        const int idx = m_zoomBox->findText(text);
        const int data = idx >= 0 ? m_zoomBox->itemData(idx).toInt() : 0;
        if (data == -1) t->view()->setZoomMode(DocumentView::ZoomMode::FitWidth);
        else if (data == -2) t->view()->setZoomMode(DocumentView::ZoomMode::FitPage);
        else {
            QString num = text;
            num.remove('%');
            bool ok = false;
            const double z = num.trimmed().toDouble(&ok);
            if (ok && z > 0) t->view()->setZoom(z / 100.0);
        }
        t->view()->setFocus();
        updateZoomWidgets();
    };
    connect(m_zoomBox, &QComboBox::activated, this, applyZoom);
    connect(m_zoomBox->lineEdit(), &QLineEdit::returnPressed, this, applyZoom);
    leave(m_zoomBox);

    // The tools, or in a narrow window one button that shows the tool in use.
    m_toolRow = new QWidget(primary);
    m_toolRow->setObjectName(QStringLiteral("toolRow"));
    auto* tools = new QHBoxLayout(m_toolRow);
    m_toolRowLayout = tools;
    tools->setContentsMargins(0, 0, 0, 0);
    tools->setSpacing(look().px(2));
    for (QAction* a : m_toolGroup->actions())
        if (ToolMode(a->data().toInt()) != ToolMode::Browse) tools->addWidget(button(a));
    m_toolButton = new QToolButton(primary);
    m_toolButton->setFocusPolicy(Qt::NoFocus);
    m_toolButton->setPopupMode(QToolButton::InstantPopup);
    m_toolButton->setToolTip(tr("Tools"));
    auto* toolMenu = new QMenu(m_toolButton);
    toolMenu->addActions(m_toolGroup->actions());
    toolMenu->addSeparator();
    toolMenu->addAction(tr("Annotation &Color…"), this, &MainWindow::chooseToolColor);
    m_toolButton->setMenu(toolMenu);
    m_iconButtons.append(m_toolButton);

    m_colorButton = new QToolButton(primary);
    m_colorButton->setToolTip(tr("Annotation color"));
    connect(m_colorButton, &QToolButton::clicked, this, &MainWindow::chooseToolColor);
    m_colorButton->setFocusPolicy(Qt::NoFocus);
    m_iconButtons.append(m_colorButton);

    m_widthBox = new QDoubleSpinBox(primary);
    m_widthBox->setObjectName(QStringLiteral("penWidthBox"));
    m_widthBox->setRange(0.5, 24);
    m_widthBox->setSingleStep(0.5);
    m_widthBox->setDecimals(1);
    m_widthBox->setSuffix(tr(" pt"));
    m_widthBox->setToolTip(tr("Pen width"));
    connect(m_widthBox, &QDoubleSpinBox::valueChanged, this, [this](double v) {
        ToolOptions::instance().penWidth = v;
        Settings::saveToolOptions();
        for (MainWindow* w : g_windows)
            if (w != this) w->updateColorButton();   // here it would rewrite the number being typed
    });

    row->addWidget(m_widthBox);
    row->addWidget(m_colorButton);
    row->addWidget(m_toolRow);
    row->addWidget(m_toolButton);
    addGap();
    m_toolLine = line(primary, 18);
    row->addWidget(m_toolLine);
    addGap();
    row->addWidget(m_pageEdit);
    row->addWidget(m_pageCount);
    addGap();
    row->addWidget(m_zoomBox);
    addGap();
    m_findLine = line(primary, 18);
    row->addWidget(m_findLine);
    addGap();
    m_findButton = button(m_find);
    row->addWidget(m_findButton);
    m_presentButton = button(m_presentStart);
    row->addWidget(m_presentButton);
    m_menuButton = new QToolButton(primary);
    m_menuButton->setIcon(omarchyIcon("menu"));
    m_menuButton->setToolTip(tr("Menu (F10)"));
    m_menuButton->setFocusPolicy(Qt::NoFocus);
    m_menuButton->setPopupMode(QToolButton::InstantPopup);
    m_menuButton->setMenu(m_menu);
    m_iconButtons.append(m_menuButton);
    connect(new QShortcut(QKeySequence(Qt::Key_F10), this), &QShortcut::activated, m_menuButton,
            &QToolButton::showMenu);
    row->addWidget(m_menuButton);
    headerLayout->addWidget(primary);

    // Contextual sub-row for text boxes, hidden until the Text Box tool or a text box is active.
    m_textBar = new QWidget(header);
    m_textBar->setObjectName(QStringLiteral("textBar"));
    m_textBar->setAttribute(Qt::WA_StyledBackground);
    m_textBar->hide();
    m_textBarLayout = new QHBoxLayout(m_textBar);

    m_fontBox = new QComboBox(m_textBar);
    m_fontBox->setObjectName(QStringLiteral("textFontBox"));
    m_fontBox->setToolTip(tr("Font"));
    m_fontBox->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    for (const auto& [name, family] : {std::pair("Helv", "Helvetica"), std::pair("TiRo", "Times"), std::pair("Cour", "Courier")})
        m_fontBox->addItem(QString::fromLatin1(family), QString::fromLatin1(name));
    connect(m_fontBox, &QComboBox::activated, this, [this] {
        changeTextStyle([this](TextStyle& s) { s.font = m_fontBox->currentData().toString(); });
        focusTextBox();
    });

    m_textColorButton = new QToolButton(m_textBar);
    m_textColorButton->setObjectName(QStringLiteral("textColorButton"));
    m_textColorButton->setToolTip(tr("Text color"));
    m_textColorButton->setFocusPolicy(Qt::NoFocus);
    m_textColorButton->setPopupMode(QToolButton::InstantPopup);
    m_textColorMenu = new QMenu(m_textColorButton);
    const std::pair<QString, QColor> textColors[] = {
        {tr("Black"), QColor(0, 0, 0)},       {tr("Gray"), QColor(117, 117, 117)}, {tr("Red"), QColor(229, 57, 53)},
        {tr("Orange"), QColor(245, 124, 0)},  {tr("Green"), QColor(56, 142, 60)},  {tr("Blue"), QColor(25, 118, 210)},
        {tr("Purple"), QColor(142, 36, 170)}, {tr("White"), QColor(255, 255, 255)}};
    for (const auto& [name, color] : textColors) {
        QAction* a = m_textColorMenu->addAction(name, this, [this, color = color] { setTextColor(color); });
        a->setIconVisibleInMenu(true);
        m_textColorActions.append({a, color});
    }
    m_textColorMenu->addSeparator();
    QAction* moreColors = m_textColorMenu->addAction(tr("More Colors…"), this, &MainWindow::chooseToolColor);
    moreColors->setIconVisibleInMenu(false);
    m_textColorButton->setMenu(m_textColorMenu);
    m_textBarButtons.append(m_textColorButton);

    m_textSizeBox = new QDoubleSpinBox(m_textBar);
    m_textSizeBox->setObjectName(QStringLiteral("textSizeBox"));
    m_textSizeBox->setToolTip(tr("Font size"));
    m_textSizeBox->setRange(4, 96);
    m_textSizeBox->setSingleStep(1);
    m_textSizeBox->setDecimals(1);
    m_textSizeBox->setSuffix(tr(" pt"));
    connect(m_textSizeBox, &QDoubleSpinBox::valueChanged, this, [this](double v) {
        changeTextStyle([v](TextStyle& s) { s.size = v; });
    });
    connect(m_textSizeBox, &QDoubleSpinBox::editingFinished, this, [this] {
        if (m_textSizeBox->hasFocus()) focusTextBox();   // Enter: back to typing
    });

    m_textBarLayout->addWidget(m_fontBox);
    m_textBarLayout->addWidget(m_textColorButton);
    m_textBarLayout->addWidget(m_textSizeBox);
    m_formatLine = line(m_textBar, 16);
    m_textBarLayout->addWidget(m_formatLine);

    const auto addFormat = [this](TextFormat format, const char* icon, const QString& text, QKeySequence::StandardKey key) {
        auto* a = new QAction(omarchyIcon(icon), text, this);
        a->setIconVisibleInMenu(false);
        a->setCheckable(true);
        // The editor handles the keys: outside of it they mean something else, such as Ctrl+B.
        if (key != QKeySequence::UnknownKey)
            a->setToolTip(QStringLiteral("%1 (%2)").arg(text, QKeySequence(key).toString(QKeySequence::NativeText)));
        connect(a, &QAction::triggered, this, [this, format] {
            if (auto* t = currentTab()) t->view()->annotations()->toggleTextFormat(format);
            updateTextFormatButtons();
            focusTextBox();
        });
        m_formatActions.insert(format, a);
        auto* b = new QToolButton(m_textBar);
        b->setDefaultAction(a);
        b->setToolButtonStyle(Qt::ToolButtonIconOnly);
        b->setFocusPolicy(Qt::NoFocus);
        b->setProperty(AnnotationController::kKeepsTextBoxOpen, true);
        m_formatButtons.append(b);
        m_textBarButtons.append(b);
        m_textBarLayout->addWidget(b);
    };
    addFormat(TextFormat::Bold, "bold", tr("Bold"), QKeySequence::Bold);
    addFormat(TextFormat::Italic, "italic", tr("Italic"), QKeySequence::Italic);
    addFormat(TextFormat::Underline, "underline", tr("Underline"), QKeySequence::Underline);
    addFormat(TextFormat::BulletedList, "list-bullet", tr("Bulleted List"), QKeySequence::UnknownKey);
    addFormat(TextFormat::NumberedList, "list-number", tr("Numbered List"), QKeySequence::UnknownKey);
    m_textBarLayout->addStretch(1);

    // Choosing a font, size, color or format leaves the open text box alive.
    for (QWidget* w : std::initializer_list<QWidget*>{m_fontBox, m_textColorButton, m_textSizeBox})
        w->setProperty(AnnotationController::kKeepsTextBoxOpen, true);

    headerLayout->addWidget(m_textBar);

    setTabOrder(m_pageEdit, m_zoomBox);
    scaleHeader();
    return header;
}

// Header metrics and icons follow the text size.
void MainWindow::scaleHeader()
{
    const ThemeLook& l = look();
    m_headerLayout->setContentsMargins(l.px(8), l.px(5), l.px(8), l.px(5));
    m_headerLayout->setSpacing(l.px(2));
    m_toolRowLayout->setSpacing(l.px(2));
    for (QWidget* divider : {m_toolLine, m_findLine}) divider->setFixedSize(1, l.px(18));
    for (QSpacerItem* sp : std::as_const(m_headerSpacers))
        sp->changeSize(l.px(6), 0, QSizePolicy::Fixed, QSizePolicy::Minimum);
    m_headerLayout->invalidate();
    for (QToolButton* b : std::as_const(m_iconButtons)) b->setIconSize(QSize(l.px(18), l.px(18)));

    m_textBarLayout->setContentsMargins(l.px(8), l.px(4), l.px(8), l.px(4));
    m_textBarLayout->setSpacing(l.px(2));
    m_formatLine->setFixedSize(1, l.px(16));
    for (QToolButton* b : std::as_const(m_textBarButtons)) b->setIconSize(QSize(l.px(16), l.px(16)));
    const QFont appFont = QApplication::font();
    const QFontMetrics fm(appFont);
    for (int i = 0; i < m_fontBox->count(); ++i) {
        QFont f = appFont;
        f.setFamily(TextBoxEditor::pageFont(m_fontBox->itemData(i).toString()).family());
        m_fontBox->setItemData(i, f, Qt::FontRole);
    }
    m_fontBox->setMinimumWidth(fm.horizontalAdvance(QStringLiteral("Helvetica")) + l.px(38));
    m_textSizeBox->setFixedWidth(fm.horizontalAdvance(QStringLiteral("96.0 pt")) + l.px(36));
    m_textBarLayout->invalidate();

    updateTextColorMenuIcons();
    updateColorButton();
    layoutHeader();
    if (m_toast) placeToast();
}

void MainWindow::layoutHeader()
{
    const double wide = width() / look().textScale;
    const bool has = currentTab();
    const bool pdf = has && currentTab()->document()->isPdf();
    const bool allTools = has && wide >= kAllToolsWidth;
    const ToolMode tool = currentTool();
    const bool showToolOpts = has && wide >= kToolOptionsWidth;
    const bool showColor = showToolOpts && toolHasColor(tool) && tool != ToolMode::FreeText;
    const bool showWidth = showToolOpts && tool == ToolMode::Pen;
    m_toolRow->setVisible(allTools);
    m_toolButton->setVisible(has && !allTools);
    m_colorButton->setVisible(showColor);
    m_widthBox->setVisible(showWidth);
    // An empty window needs only the menu.
    for (QWidget* w : {static_cast<QWidget*>(m_sidebarButton), m_toolLine, static_cast<QWidget*>(m_pageEdit),
                       static_cast<QWidget*>(m_pageCount), m_findLine, static_cast<QWidget*>(m_findButton)})
        w->setVisible(has);
    m_presentButton->setVisible(has && wide >= kPresentButtonWidth);
    m_zoomBox->setVisible(has && wide >= ((showColor || showWidth) ? kZoomWithToolsWidth : kZoomBoxWidth));
    if (m_textBar) m_textBar->setVisible(pdf && hasTextOptions());
}

bool MainWindow::event(QEvent* e)
{
    if (e->type() == QEvent::DevicePixelRatioChange && m_colorButton) {
        updateTextColorMenuIcons();
        updateColorButton();
    }
    return QMainWindow::event(e);
}

void MainWindow::showEvent(QShowEvent* e)
{
    QMainWindow::showEvent(e);
    layoutHeader();
}

void MainWindow::resizeEvent(QResizeEvent* e)
{
    QMainWindow::resizeEvent(e);
    layoutHeader();
    placeToast();
}

void MainWindow::changeEvent(QEvent* e)
{
    QMainWindow::changeEvent(e);
    if ((e->type() == QEvent::StyleChange || e->type() == QEvent::PaletteChange) && m_menuButton) scaleHeader();
}

// ---------------------------------------------------------------- messages & help

// A short message in the corner. 0 ms: until the next one.
void MainWindow::showMessage(const QString& text, int ms)
{
    m_toastTimer->stop();
    m_toast->setText(text);
    m_toast->setVisible(!text.isEmpty());
    if (text.isEmpty()) return;
    placeToast();
    m_toast->raise();
    if (ms > 0) m_toastTimer->start(ms);
}

void MainWindow::placeToast()
{
    const int margin = look().px(12);
    QSize size = m_toast->sizeHint();
    size.setWidth(std::min(size.width(), std::max(0, width() - 2 * margin)));
    m_toast->setGeometry(QRect(QPoint(margin, height() - size.height() - margin), size));
}

void MainWindow::showShortcuts()
{
    const auto of = [](const QAction* a, const QString& text = {}) {
        QStringList keys;
        for (const QKeySequence& k : a->shortcuts())
            if (k[0].key() != Qt::Key_Backtab) keys << k.toString(QKeySequence::NativeText);   // Shift+Tab again
        return HelpOverlay::Shortcut{text.isEmpty() ? a->text().remove(QLatin1Char('&')).remove(QStringLiteral("…"))
                                                    : text, keys};
    };
    QVector<HelpOverlay::Shortcut> tools;
    for (const QAction* a : m_toolGroup->actions())
        if (!a->shortcut().isEmpty()) tools << of(a);
    tools << HelpOverlay::Shortcut{tr("Delete annotation"), {tr("Delete"), tr("Backspace")}}
          << HelpOverlay::Shortcut{tr("Close box, bar or selection"), {tr("Escape")}};
    new HelpOverlay(
        {{tr("Reading"),
          {{tr("Scroll"), {tr("Up"), tr("Down")}},
           {tr("A screenful down or up"), {tr("Space"), tr("Shift+Space")}},
           {tr("Next or previous page"), {tr("Right"), tr("Left")}},
           {tr("First or last page"), {tr("Home"), tr("End")}},
           of(m_goTo), of(m_goBack), of(m_goForward), of(m_bookmark), of(m_find), of(m_findNext), of(m_findPrev)}},
         {tr("Tools"), tools},
         {tr("Text Box"),
          {{tr("Bold"), {QKeySequence(QKeySequence::Bold).toString(QKeySequence::NativeText)}},
           {tr("Italic"), {QKeySequence(QKeySequence::Italic).toString(QKeySequence::NativeText)}},
           {tr("Underline"), {QKeySequence(QKeySequence::Underline).toString(QKeySequence::NativeText)}},
           {tr("Finish text box"), {tr("Ctrl+Enter")}}}},
         {tr("View"),
          {of(m_zoomIn), of(m_zoomOut), {tr("Zoom at cursor"), {tr("Ctrl+Wheel"), tr("Super+Wheel")}},
           of(m_zoomReset), of(m_fitWidth), of(m_fitPage), of(m_twoPage), of(m_rotateCw), of(m_rotateCcw), of(m_dark),
           of(m_sidebar, tr("Sidebar")), of(m_fullScreen), of(m_presentStart), of(m_presentCurrent)}},
         {tr("Document"),
          {of(m_open), of(m_save), of(m_saveAs), of(m_print), of(m_undo), of(m_redo), of(m_copy),
           of(m_selectAll, tr("Select all text on page"))}},
         {tr("Window"),
          {{tr("Menu"), {QStringLiteral("F10")}}, of(m_nextTab), of(m_prevTab),
           {tr("Jump to tab"), {tr("Alt+1..9")}}, of(m_closeTabAct), of(m_reopenAct), of(m_preferences),
           of(m_shortcuts), of(m_quit)}}},
        this);
}

// ---------------------------------------------------------------- tabs

DocumentTab* MainWindow::currentTab() const
{
    return qobject_cast<DocumentTab*>(m_tabs->currentWidget());
}

DocumentTab* MainWindow::tabAt(int index) const
{
    return qobject_cast<DocumentTab*>(m_tabs->widget(index));
}

int MainWindow::findTab(const QString& path) const
{
    const QString canonical = QFileInfo(path).canonicalFilePath();
    for (int i = 0; i < m_tabs->count(); ++i)
        if (QFileInfo(tabAt(i)->path()).canonicalFilePath() == canonical) return i;
    return -1;
}

void MainWindow::openFiles(const QStringList& paths)
{
    for (const QString& p : paths) openFile(p);
}

MainWindow* MainWindow::windowWithFile(const QString& path)
{
    for (MainWindow* w : g_windows)
        if (w->findTab(path) >= 0) return w;
    return nullptr;
}

void MainWindow::openFromLauncher(const QStringList& paths, const QByteArray& token)
{
    auto* target = qobject_cast<MainWindow*>(QApplication::activeWindow());
    if (!target && !g_windows.isEmpty()) target = g_windows.last();
    const bool anyNew = std::any_of(paths.cbegin(), paths.cend(), [](const QString& p) { return !windowWithFile(p); });
    if (!target || (Settings::openInNewWindow() && anyNew)) {
        target = new MainWindow;
        target->show();
    }
    target->openFiles(paths);
    // A file that was already open may be in another window.
    if (MainWindow* w = paths.isEmpty() ? nullptr : windowWithFile(paths.last())) target = w;
    target->activateWithToken(token);
}

bool MainWindow::openFile(const QString& path, const Settings::FileState& state)
{
    if (!QFileInfo::exists(path)) {
        showMessage(tr("File not found: %1").arg(path), 5000);
        return false;
    }
    // Already open (in any window)? Switch to it.
    for (MainWindow* w : g_windows) {
        const int existing = w->findTab(path);
        if (existing >= 0) {
            w->m_tabs->setCurrentIndex(existing);
            if (w != this) w->activateWindow();
            return true;
        }
    }
    DocumentTab* tab = DocumentTab::open(path, this);
    if (!tab) return false;
    DocumentView* v = tab->view();
    v->setDarkMode(m_dark->isChecked());

    const int idx = m_tabs->addTab(tab, escapeAmpersands(tab->displayName()));
    connect(tab, &DocumentTab::titleChanged, this, [this, tab] {
        updateTabTitle(tab);
        updateActions();
    });
    connect(tab, &DocumentTab::statusMessage, this, [this](const QString& m) { showMessage(m, 6000); });
    connect(v->annotations(), &AnnotationController::textStyleChanged, this, [this, tab] {
        if (tab == currentTab()) updateColorButton();
    });
    connect(v->annotations(), &AnnotationController::textFormatChanged, this, [this, tab] {
        if (tab == currentTab()) updateTextFormatButtons();
    });
    connect(tab->document(), &Document::undoStateChanged, this, [this, tab] {
        if (tab == currentTab()) updateActions();
    });
    connect(v, &DocumentView::currentPageChanged, this, [this, tab] {
        if (tab == currentTab()) updatePageWidgets();
    });
    connect(v, &DocumentView::zoomChanged, this, [this, tab] {
        if (tab == currentTab()) updateZoomWidgets();
    });
    connect(v, &DocumentView::historyChanged, this, [this, tab] {
        if (tab == currentTab()) updateActions();
    });
    connect(tab->document(), &Document::pageSizesChanged, this, [this, tab] {
        if (tab == currentTab()) updatePageWidgets();
    });
    m_tabs->setCurrentIndex(idx);

    const Settings::FileState st = state.valid ? state : Settings::fileState(path);
    // Apply after the tab got its real size, so fit modes and page positions are right.
    QTimer::singleShot(0, tab, [this, tab, st] {
        tab->applyState(st);
        if (tab == currentTab()) m_sidebar->setChecked(tab->sidebarVisible());
        tab->view()->setFocus();
    });
    Settings::addRecentFile(tab->path());
    return true;
}

void MainWindow::closeTab(int index)
{
    DocumentTab* tab = tabAt(index);
    if (!tab || !tab->maybeSave()) return;
    tab->saveState();
    m_closed.append({tab->path(), tab->state()});
    if (m_closed.size() > 20) m_closed.removeFirst();
    m_tabs->removeTab(index);
    tab->deleteLater();
    updateActions();
    updateColorButton();
}

void MainWindow::reopenClosedTab()
{
    while (!m_closed.isEmpty()) {
        const auto [path, st] = m_closed.takeLast();
        if (openFile(path, st)) return;
    }
}

void MainWindow::updateTabTitle(DocumentTab* tab)
{
    const int i = m_tabs->indexOf(tab);
    if (i < 0) return;
    const QString name = tab->displayName();
    m_tabs->setTabText(i, (tab->isModified() ? QStringLiteral("• ") : QString()) + escapeAmpersands(name));
    m_tabs->setTabToolTip(i, tab->path());
    if (tab == currentTab()) {
        m_title->setText((tab->isModified() ? QStringLiteral("• ") : QString()) + name);
        m_title->setToolTip(tab->path());
        const QString title = tab->document()->title();
        setWindowTitle((tab->isModified() ? QStringLiteral("• ") : QString()) +
                       (title.isEmpty() ? name : QStringLiteral("%1 — %2").arg(title, name)) + QStringLiteral(" — Waddle"));
    }
}

void MainWindow::onCurrentTabChanged()
{
    if (auto* t = currentTab()) {
        updateTabTitle(t);
        m_sidebar->setChecked(t->sidebarVisible());
        t->view()->setTool(currentTool());
        t->view()->setFocus();
    } else {
        setWindowTitle(QStringLiteral("Waddle"));
        m_title->setText(QStringLiteral("Waddle"));
        m_title->setToolTip(QString());
        m_start->reload();
        m_start->setFocus();
    }
    updateActions();
    updateColorButton();
}

void MainWindow::updateActions()
{
    DocumentTab* t = currentTab();
    const bool has = t != nullptr;
    const bool pdf = has && t->document()->isPdf();
    for (QAction* a : {m_closeTabAct, m_print, m_copy, m_selectAll, m_find, m_findNext, m_findPrev, m_zoomIn,
                       m_zoomOut, m_zoomReset, m_fitWidth, m_fitPage, m_rotateCw, m_rotateCcw, m_presentStart,
                       m_presentCurrent, m_goTo, m_nextPage, m_prevPage, m_firstPage, m_lastPage, m_sidebar,
                       m_twoPage, m_bookmark})
        a->setEnabled(has);
    m_save->setEnabled(pdf && t->hasUnsavedWork());
    m_saveAs->setEnabled(pdf);
    m_undo->setEnabled(pdf && t->document()->canUndo());
    m_redo->setEnabled(pdf && t->document()->canRedo());
    m_goBack->setEnabled(has && t->view()->canGoBack());
    m_goForward->setEnabled(has && t->view()->canGoForward());
    m_exportAnnots->setEnabled(pdf);
    m_deleteAnnot->setEnabled(pdf);
    m_reopenAct->setEnabled(!m_closed.isEmpty());
    for (QAction* a : m_toolGroup->actions()) {
        const ToolMode m = ToolMode(a->data().toInt());
        a->setEnabled(has && (pdf || !toolNeedsPdf(m)));
    }
    m_pageEdit->setEnabled(has);
    m_zoomBox->setEnabled(has);
    updatePageWidgets();
    updateZoomWidgets();
    m_readOnly->setVisible(has && !pdf);
    m_saveButton->setVisible(m_save->isEnabled());
    if (!has && m_pages->currentWidget() != m_start) m_start->reload();
    m_pages->setCurrentWidget(has ? static_cast<QWidget*>(m_tabs) : m_start);
    layoutHeader();
    if (has && !pdf && toolNeedsPdf(currentTool())) setTool(ToolMode::Select);
}

void MainWindow::updatePageWidgets()
{
    auto* t = currentTab();
    if (!t) {
        m_pageEdit->clear();
        m_pageCount->clear();
        return;
    }
    Document* doc = t->document();
    const int page = t->view()->currentPage();
    if (!m_pageEdit->hasFocus()) m_pageEdit->setText(doc->pageLabel(page));
    // A printed number says little without the page's position in the file.
    if (doc->pageLabel(page) == QString::number(page + 1))
        m_pageCount->setText(tr("of %1").arg(doc->pageCount()));
    else
        m_pageCount->setText(tr("(%1 of %2)").arg(page + 1).arg(doc->pageCount()));
}

void MainWindow::updateZoomWidgets()
{
    auto* t = currentTab();
    if (t) m_twoPage->setChecked(t->view()->twoPage());
    if (!t || m_zoomBox->lineEdit()->hasFocus()) return;
    const auto mode = t->view()->zoomMode();
    if (mode == DocumentView::ZoomMode::FitWidth) m_zoomBox->setEditText(tr("Fit Width"));
    else if (mode == DocumentView::ZoomMode::FitPage) m_zoomBox->setEditText(tr("Fit Page"));
    else m_zoomBox->setEditText(QStringLiteral("%1%").arg(qRound(t->view()->zoom() * 100)));
    m_zoomBox->lineEdit()->setCursorPosition(0);   // show the start of the text
}

void MainWindow::updateRecentMenu()
{
    m_recentMenu->clear();
    const QStringList files = Settings::recentFiles();
    for (const QString& f : files) {
        QAction* a = m_recentMenu->addAction(escapeAmpersands(QFileInfo(f).fileName()), this,
                                             [this, f] { openFile(f); });
        a->setToolTip(f);
        a->setEnabled(QFileInfo::exists(f));
    }
    if (files.isEmpty()) m_recentMenu->addAction(tr("No recent files"))->setEnabled(false);
    m_recentMenu->addSeparator();
    m_recentMenu->addAction(tr("Clear List"), this, [] { Settings::clearRecentFiles(); });
}

// ---------------------------------------------------------------- tools

ToolMode MainWindow::currentTool() const
{
    return ToolMode(m_toolGroup->checkedAction()->data().toInt());
}

void MainWindow::setTool(ToolMode tool)
{
    m_toolActions.value(int(tool))->setChecked(true);
    if (auto* t = currentTab()) t->view()->setTool(tool);
    updateColorButton();
}

QPixmap MainWindow::colorDot(const QColor& color, int size) const
{
    const qreal dpr = devicePixelRatioF();
    QPixmap pm(QSize(size, size) * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(look().line(128), 1));
    p.setBrush(color);
    const double inset = std::max(1.5, size / 9.0);
    p.drawEllipse(QRectF(inset, inset, size - 2 * inset, size - 2 * inset));
    return pm;
}

void MainWindow::updateTextColorMenuIcons()
{
    const int size = look().px(14);
    for (const auto& [action, color] : std::as_const(m_textColorActions))
        action->setIcon(QIcon(colorDot(color, size)));
}

std::optional<TextStyle> MainWindow::textBoxStyle() const
{
    const auto* t = currentTab();
    return t ? t->view()->annotations()->textStyle() : std::nullopt;
}

bool MainWindow::hasTextOptions() const
{
    return currentTool() == ToolMode::FreeText || textBoxStyle().has_value();
}

void MainWindow::updateColorButton()
{
    const ToolMode tool = currentTool();
    m_toolButton->setIcon(m_toolActions.value(int(tool))->icon());
    m_colorButton->setIcon(QIcon(colorDot(ToolOptions::instance().color(tool), look().px(18))));

    {
        const QSignalBlocker blocker(m_widthBox);
        if (m_widthBox->value() != ToolOptions::instance().penWidth)
            m_widthBox->setValue(ToolOptions::instance().penWidth);
    }

    const TextStyle style = textBoxStyle().value_or(ToolOptions::instance().textStyle());
    m_textColorButton->setIcon(QIcon(colorDot(style.color, look().px(16))));
    {
        const QSignalBlocker blocker(m_fontBox);
        const int idx = m_fontBox->findData(style.font);
        m_fontBox->setCurrentIndex(idx >= 0 ? idx : 0);
    }
    {
        const QSignalBlocker blocker(m_textSizeBox);
        if (m_textSizeBox->value() != style.size)
            m_textSizeBox->setValue(style.size);   // it would rewrite a number being typed
    }

    const bool hasBox = textBoxStyle().has_value();
    m_formatLine->setVisible(hasBox);
    for (QToolButton* b : std::as_const(m_formatButtons)) b->setVisible(hasBox);
    updateTextFormatButtons();
    if (m_menuButton) layoutHeader();
}

void MainWindow::updateTextFormatButtons()
{
    const auto* t = currentTab();
    for (auto it = m_formatActions.cbegin(); it != m_formatActions.cend(); ++it)
        it.value()->setChecked(t && t->view()->annotations()->hasTextFormat(it.key()));
}

// For the open or selected text box, and for new ones.
void MainWindow::changeTextStyle(const std::function<void(TextStyle&)>& change)
{
    TextStyle next = ToolOptions::instance().textStyle();
    change(next);
    ToolOptions::instance().setTextStyle(next);
    Settings::saveToolOptions();
    if (auto style = textBoxStyle()) {
        change(*style);
        currentTab()->view()->annotations()->setTextStyle(*style);
    }
    for (MainWindow* w : g_windows) w->updateColorButton();
}

void MainWindow::setTextColor(const QColor& color)
{
    changeTextStyle([&color](TextStyle& s) { s.color = color; });
    focusTextBox();
}

void MainWindow::focusTextBox()
{
    if (auto* t = currentTab()) t->view()->annotations()->focusEditor();
}

void MainWindow::chooseToolColor()
{
    if (hasTextOptions()) {
        const TextStyle style = textBoxStyle().value_or(ToolOptions::instance().textStyle());
        const QColor c = QColorDialog::getColor(style.color, this, tr("Text Color"));
        if (c.isValid()) setTextColor(c);
        return;
    }
    ToolMode tool = currentTool();
    if (!toolHasColor(tool)) tool = ToolMode::Highlight;
    const QColor c = QColorDialog::getColor(ToolOptions::instance().color(tool), this, tr("Annotation Color"));
    if (!c.isValid()) return;
    ToolOptions::instance().colors[int(tool)] = c;
    Settings::saveToolOptions();
    for (MainWindow* w : g_windows) w->updateColorButton();
}

// ---------------------------------------------------------------- presentation & window

void MainWindow::startPresentation(bool fromCurrent)
{
    auto* t = currentTab();
    if (!t) return;
    t->view()->annotations()->commitTextBox();
    if (m_presentation) m_presentation->close();
    QScreen* screen = nullptr;
    const QString wanted = Settings::presentationScreen();
    for (QScreen* s : QGuiApplication::screens())
        if (!wanted.isEmpty() && s->name() == wanted) screen = s;
    if (!screen) screen = this->screen();
    const int start = fromCurrent ? t->view()->currentPage() : 0;
    auto* w = new PresentationWindow(t->sharedDocument(), start, screen);
    m_presentation = w;
    QPointer<DocumentTab> tab(t);
    connect(w, &PresentationWindow::finished, this, [tab](int page) {
        if (tab) tab->view()->goToPage(page);   // back to the tab at the presented page
    });
    w->showFullScreen();
    w->raise();
    w->activateWindow();
}

void MainWindow::toggleFullScreen()
{
    // showFullScreen() and showNormal() would forget that the window was maximized.
    setWindowState(windowState() ^ Qt::WindowFullScreen);
    m_fullScreen->setChecked(isFullScreen());
}

void MainWindow::openDialog()
{
    QString dir;
    if (auto* t = currentTab()) dir = QFileInfo(t->path()).absolutePath();
    const QStringList files = QFileDialog::getOpenFileNames(this, tr("Open Document"), dir, tr(kOpenFilter));
    openFiles(files);
}

void MainWindow::showAbout()
{
    AboutDialog dlg(this);
    dlg.exec();
}

void MainWindow::showPreferences()
{
    PreferencesDialog dlg(this);
    dlg.exec();
}

void MainWindow::activateWithToken(const QByteArray& token)
{
    if (isMinimized()) showNormal();
    show();
    raise();
    // Wayland: focus stealing is blocked unless we present the launcher's activation token.
    if (!token.isEmpty()) qputenv("XDG_ACTIVATION_TOKEN", token);
    activateWindow();
    if (windowHandle()) windowHandle()->requestActivate();
    QTimer::singleShot(300, this, [this] {
        if (!isActiveWindow()) QApplication::alert(this);
    });
}

void MainWindow::restoreSession()
{
    int current = 0;
    const auto entries = Settings::session(&current);
    // Files that can't be opened get no tab, so `current` isn't a tab index.
    QWidget* selected = nullptr;
    for (int i = 0; i < entries.size(); ++i)
        if (openFile(entries[i].path, entries[i].state) && (!selected || i <= current))
            selected = m_tabs->currentWidget();
    m_tabs->setCurrentWidget(selected);
}

void MainWindow::saveSession()
{
    if (!g_saveSessions) return;
    const auto* active = qobject_cast<MainWindow*>(QApplication::activeWindow());
    QVector<Settings::SessionEntry> entries;
    int current = 0;
    for (MainWindow* w : std::as_const(g_windows)) {
        if (!w->isVisible()) continue;   // closed, waiting for deletion
        for (int i = 0; i < w->m_tabs->count(); ++i) {
            if (i == w->m_tabs->currentIndex() && (!active || w == active)) current = int(entries.size());
            entries.append({w->tabAt(i)->path(), w->tabAt(i)->state()});
        }
    }
    Settings::setSession(entries, current);
}

void MainWindow::setSessionSavingEnabled(bool on) { g_saveSessions = on; }

bool MainWindow::quitAll()
{
    // Ask first, so Cancel leaves every window open, and save the session
    // while all the windows still exist.
    const QList<MainWindow*> all = g_windows;
    for (MainWindow* w : all)
        if (!w->maybeSaveTabs()) return false;
    saveSession();
    g_quitting = true;
    for (MainWindow* w : all) w->close();
    g_quitting = false;
    return true;
}

bool MainWindow::maybeSaveTabs()
{
    const int current = m_tabs->currentIndex();
    for (int i = 0; i < m_tabs->count(); ++i) {
        if (!tabAt(i)->hasUnsavedWork()) continue;
        m_tabs->setCurrentIndex(i);   // show the document the prompt is about
        if (!tabAt(i)->maybeSave()) return false;
    }
    m_tabs->setCurrentIndex(current);
    return true;
}

void MainWindow::closeEvent(QCloseEvent* e)
{
    if (!g_quitting && !maybeSaveTabs()) {
        e->ignore();
        return;
    }
    for (int i = 0; i < m_tabs->count(); ++i) tabAt(i)->saveState();
    // Without Quit, the last window writes the session. A window closed
    // earlier is gone for good, so its tabs don't belong in it.
    const bool lastWindow = std::none_of(g_windows.cbegin(), g_windows.cend(), [this](MainWindow* w) {
        return w != this && w->isVisible();
    });
    if (!g_quitting && lastWindow) saveSession();
    setWindowState(windowState() & ~Qt::WindowFullScreen);
    Settings::setWindowGeometry(saveGeometry());
    if (m_presentation) m_presentation->close();
    e->accept();
}

void MainWindow::dragEnterEvent(QDragEnterEvent* e)
{
    if (e->mimeData()->hasUrls()) e->acceptProposedAction();
}

void MainWindow::dropEvent(QDropEvent* e)
{
    QStringList files;
    for (const QUrl& u : e->mimeData()->urls())
        if (u.isLocalFile()) files << u.toLocalFile();
    openFiles(files);
    e->acceptProposedAction();
}
