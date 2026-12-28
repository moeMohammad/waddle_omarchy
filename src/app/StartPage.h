#pragma once

#include <QWidget>

class QGridLayout;
class QLabel;
class QListWidget;
class QSpacerItem;
class QVBoxLayout;

// What an empty window shows: how to open a document, and the recent ones.
class StartPage : public QWidget {
    Q_OBJECT
public:
    explicit StartPage(QWidget* parent);
    void reload();   // the recent files

signals:
    void openRequested();
    void fileActivated(const QString& path);

protected:
    void changeEvent(QEvent* e) override;

private:
    void scaleUi();
    void updateRecentHeight();

    QWidget* m_column = nullptr;
    QVBoxLayout* m_layout = nullptr;
    QGridLayout* m_center = nullptr;
    QSpacerItem* m_openGap = nullptr;
    QSpacerItem* m_recentGap = nullptr;
    QLabel* m_recentTitle;
    QListWidget* m_recent;
};
