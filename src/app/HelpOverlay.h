#pragma once

#include <QVector>
#include <QWidget>

class QScrollArea;
class QSpacerItem;
class QVBoxLayout;

// Every shortcut on a card over the window, as in Omarchy's own apps. Escape, ? or a click
// outside the card closes it.
class HelpOverlay : public QWidget {
    Q_OBJECT
public:
    struct Shortcut {
        QString text;
        QStringList keys;   // the ways to do it, each like "Ctrl+Shift+S"
    };
    struct Group {
        QString title;
        QVector<Shortcut> shortcuts;
    };
    HelpOverlay(const QVector<Group>& groups, QWidget* window);

protected:
    bool event(QEvent* e) override;
    bool eventFilter(QObject* watched, QEvent* e) override;
    void paintEvent(QPaintEvent* e) override;
    void keyPressEvent(QKeyEvent* e) override;
    void mousePressEvent(QMouseEvent* e) override;

private:
    void place();

    QVector<Group> m_groups;
    QWidget* m_card;
    QVBoxLayout* m_cardLayout;
    QSpacerItem* m_topSpacer;
    QScrollArea* m_scroll;
};
