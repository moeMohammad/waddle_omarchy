#pragma once

#include <QVector>
#include <QWidget>

#include <functional>

class QHBoxLayout;
class QLabel;
class QLineEdit;
class QSpacerItem;
class QTimer;
class QToolButton;
class SearchController;

// Find bar shown under the toolbar of a tab: Enter/F3 next, Shift+Enter/Shift+F3 previous, Esc closes.
class SearchBar : public QWidget {
    Q_OBJECT
public:
    explicit SearchBar(QWidget* parent = nullptr);

    void setController(SearchController* controller, std::function<int()> currentPage);
    void activate();   // show + focus + select text
    void next();
    void previous();

signals:
    void closed();

protected:
    void keyPressEvent(QKeyEvent* e) override;
    void changeEvent(QEvent* e) override;

private:
    void scaleUi();
    void startSearch();
    void closeBar();
    void updateLabel();

    SearchController* m_controller = nullptr;
    std::function<int()> m_currentPage;
    QHBoxLayout* m_layout = nullptr;
    QSpacerItem* m_labelGap = nullptr;
    QVector<QToolButton*> m_iconButtons;
    QLineEdit* m_edit = nullptr;
    QToolButton* m_matchCase;
    QToolButton* m_wholeWord;
    QLabel* m_label;
    QTimer* m_debounce;
};
