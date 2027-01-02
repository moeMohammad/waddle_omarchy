#pragma once

#include "app/Settings.h"
#include "tools/ToolMode.h"

#include <QHash>
#include <QMainWindow>
#include <QPair>
#include <QPointer>
#include <QVector>

#include <functional>
#include <optional>

class DocumentTab;
class PresentationWindow;
class StartPage;
class QAction;
class QActionGroup;
class QComboBox;
class QDoubleSpinBox;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QMenu;
class QSpacerItem;
class QStackedWidget;
class QTabWidget;
class QTimer;
class QToolButton;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    MainWindow();
    ~MainWindow() override;

    void openFiles(const QStringList& paths);
    bool openFile(const QString& path, const Settings::FileState& state = {});
    void restoreSession();

    // Opens files a later launch forwarded, in a new window if the user wants that, and
    // brings the window that shows them to the front.
    static void openFromLauncher(const QStringList& paths, const QByteArray& token);
    static QList<MainWindow*> windows();
    // Writes the tabs of all open windows as one session.
    static void saveSession();
    // Off for independent --new-window instances, which must not replace the main session.
    static void setSessionSavingEnabled(bool on);
    // Quit: Save/Discard/Cancel for every window, save the session, close them all.
    // False if the user cancelled.
    static bool quitAll();

protected:
    bool event(QEvent* e) override;
    void closeEvent(QCloseEvent* e) override;
    void dragEnterEvent(QDragEnterEvent* e) override;
    void dropEvent(QDropEvent* e) override;
    void showEvent(QShowEvent* e) override;
    void resizeEvent(QResizeEvent* e) override;
    void changeEvent(QEvent* e) override;

private:
    void createActions();
    void createMenus();
    QWidget* createHeader();
    void scaleHeader();
    void layoutHeader();
    void showMessage(const QString& text, int ms);
    void placeToast();
    void showShortcuts();
    DocumentTab* currentTab() const;
    DocumentTab* tabAt(int index) const;
    int findTab(const QString& path) const;
    static MainWindow* windowWithFile(const QString& path);
    void activateWithToken(const QByteArray& token);
    void closeTab(int index);
    void reopenClosedTab();
    void onCurrentTabChanged();
    void updateTabTitle(DocumentTab* tab);
    void updateActions();
    void updatePageWidgets();
    void updateZoomWidgets();
    void updateRecentMenu();
    ToolMode currentTool() const;
    void setTool(ToolMode tool);
    void chooseToolColor();
    void updateColorButton();
    QPixmap colorDot(const QColor& color, int size) const;
    void updateTextColorMenuIcons();
    std::optional<TextStyle> textBoxStyle() const;   // of the open or selected text box
    bool hasTextOptions() const;
    void changeTextStyle(const std::function<void(TextStyle&)>& change);
    void setTextColor(const QColor& color);
    void focusTextBox();
    void updateTextFormatButtons();
    void startPresentation(bool fromCurrent);
    void toggleFullScreen();
    void openDialog();
    void showAbout();
    void showPreferences();
    bool maybeSaveTabs();   // Save / Discard / Cancel for each unsaved tab; false = cancel

    QStackedWidget* m_pages;   // the start page, or the tabs
    StartPage* m_start;
    QTabWidget* m_tabs;
    QLabel* m_toast = nullptr;           // messages, over the bottom left corner
    QTimer* m_toastTimer;
    QHash<int, QAction*> m_toolActions;
    QActionGroup* m_toolGroup;
    QVector<QPair<QString, Settings::FileState>> m_closed;   // for "reopen closed tab"
    QPointer<PresentationWindow> m_presentation;

    // header widgets
    QHBoxLayout* m_headerLayout = nullptr;
    QHBoxLayout* m_toolRowLayout = nullptr;
    QVector<QSpacerItem*> m_headerSpacers;
    QLabel* m_title;
    QLabel* m_readOnly;
    QToolButton* m_saveButton;
    QToolButton* m_sidebarButton;
    QToolButton* m_findButton;
    QToolButton* m_presentButton;
    QWidget* m_findLine;
    QWidget* m_toolRow;
    QToolButton* m_toolButton;   // in place of the row in a narrow window
    QWidget* m_toolLine;
    QToolButton* m_menuButton = nullptr;
    QVector<QToolButton*> m_iconButtons;
    QLineEdit* m_pageEdit;
    QLabel* m_pageCount;
    QComboBox* m_zoomBox;
    QToolButton* m_colorButton = nullptr;
    QDoubleSpinBox* m_widthBox;

    // contextual text box sub-row inside the header
    QWidget* m_textBar = nullptr;
    QHBoxLayout* m_textBarLayout = nullptr;
    QComboBox* m_fontBox = nullptr;
    QToolButton* m_textColorButton = nullptr;
    QMenu* m_textColorMenu = nullptr;
    QVector<QPair<QAction*, QColor>> m_textColorActions;
    QDoubleSpinBox* m_textSizeBox = nullptr;
    QWidget* m_formatLine = nullptr;
    QHash<TextFormat, QAction*> m_formatActions;   // bold, lists and so on
    QVector<QToolButton*> m_formatButtons;
    QVector<QToolButton*> m_textBarButtons;

    // actions
    QAction *m_open, *m_save, *m_saveAs, *m_closeTabAct, *m_reopenAct, *m_quit;
    QAction *m_undo, *m_redo, *m_copy, *m_selectAll, *m_find, *m_findNext, *m_findPrev, *m_deleteAnnot;
    QAction *m_zoomIn, *m_zoomOut, *m_zoomReset, *m_fitWidth, *m_fitPage, *m_rotateCw, *m_rotateCcw;
    QAction *m_dark, *m_sidebar, *m_fullScreen, *m_presentStart, *m_presentCurrent;
    QAction *m_goTo, *m_nextPage, *m_prevPage, *m_firstPage, *m_lastPage, *m_nextTab, *m_prevTab;
    QAction *m_preferences, *m_about, *m_shortcuts;
    QAction *m_goBack, *m_goForward, *m_twoPage, *m_bookmark, *m_exportAnnots, *m_print;
    QMenu* m_menu;
    QMenu* m_recentMenu;
};
