#include "StartPage.h"

#include "app/Settings.h"
#include "omarchy/Theme.h"

#include <QDir>
#include <QFileInfo>
#include <QGridLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>

namespace {
constexpr int kMostRecent = 8;

// Opens the current file with Enter as well, which item views leave to the desktop's settings.
class RecentList : public QListWidget {
public:
    using QListWidget::QListWidget;

protected:
    void keyPressEvent(QKeyEvent* e) override
    {
        if ((e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) && currentItem()) emit itemClicked(currentItem());
        else QListWidget::keyPressEvent(e);
    }
};
}

StartPage::StartPage(QWidget* parent) : QWidget(parent)
{
    auto* column = new QWidget(this);
    column->setMaximumWidth(look().px(460));
    auto* layout = new QVBoxLayout(column);
    layout->setSpacing(look().px(8));

    auto* title = new QLabel(tr("No document open"), column);
    title->setObjectName(QStringLiteral("heading"));
    layout->addWidget(title);
    auto* hint = new QLabel(tr("Drop a PDF here, or press ? for the shortcuts."), column);
    hint->setObjectName(QStringLiteral("dim"));
    hint->setWordWrap(true);
    layout->addWidget(hint);
    layout->addSpacing(look().px(8));
    auto* open = new QPushButton(tr("Open…"), column);
    open->setDefault(true);
    open->setFocusPolicy(Qt::TabFocus);
    open->setToolTip(tr("Open a document (Ctrl+O)"));
    connect(open, &QPushButton::clicked, this, &StartPage::openRequested);
    layout->addWidget(open, 0, Qt::AlignLeft);
    layout->addSpacing(look().px(20));

    m_recentTitle = new QLabel(tr("Recent").toUpper(), column);
    m_recentTitle->setObjectName(QStringLiteral("section"));
    layout->addWidget(m_recentTitle);
    m_recent = new RecentList(column);
    m_recent->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_recent->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_recent->setTextElideMode(Qt::ElideMiddle);
    m_recent->setCursor(Qt::PointingHandCursor);
    connect(m_recent, &QListWidget::itemClicked, this,
            [this](QListWidgetItem* item) { emit fileActivated(item->toolTip()); });
    layout->addWidget(m_recent);

    auto* center = new QGridLayout(this);
    center->setContentsMargins(24, 24, 24, 24);
    center->setRowStretch(0, 1);
    center->setRowStretch(2, 1);
    center->setColumnStretch(0, 1);
    center->setColumnStretch(1, 100);   // the column's full width before any margin
    center->setColumnStretch(2, 1);
    center->addWidget(column, 1, 1);
    setFocusProxy(m_recent);
    reload();
}

void StartPage::reload()
{
    m_recent->clear();
    for (const QString& path : Settings::recentFiles()) {
        if (m_recent->count() == kMostRecent) break;
        const QFileInfo file(path);
        if (!file.exists()) continue;
        auto* item = new QListWidgetItem(file.fileName(), m_recent);
        item->setToolTip(path);
    }
    m_recent->setCurrentRow(0);
    m_recentTitle->setVisible(m_recent->count() > 0);
    m_recent->setVisible(m_recent->count() > 0);
    if (m_recent->count() > 0) m_recent->setFixedHeight(m_recent->sizeHintForRow(0) * m_recent->count() + 2);
}
