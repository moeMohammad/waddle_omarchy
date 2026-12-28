#pragma once

#include <QWidget>

class QListWidget;
class QLabel;

// What an empty window shows: how to open a document, and the recent ones.
class StartPage : public QWidget {
    Q_OBJECT
public:
    explicit StartPage(QWidget* parent);
    void reload();   // the recent files

signals:
    void openRequested();
    void fileActivated(const QString& path);

private:
    QLabel* m_recentTitle;
    QListWidget* m_recent;
};
