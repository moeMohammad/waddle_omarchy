#include "StartPage.h"

#include "app/Settings.h"
#include "omarchy/Theme.h"

#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QGridLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSpacerItem>
#include <QVBoxLayout>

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
    m_column = new QWidget(this);
    m_layout = new QVBoxLayout(m_column);

    auto* title = new QLabel(tr("No document open"), m_column);
    title->setObjectName(QStringLiteral("heading"));
    m_layout->addWidget(title);
    auto* hint = new QLabel(tr("Drop a PDF here, or press ? for the shortcuts."), m_column);
    hint->setObjectName(QStringLiteral("dim"));
    hint->setWordWrap(true);
    m_layout->addWidget(hint);
    m_openGap = new QSpacerItem(0, 0, QSizePolicy::Minimum, QSizePolicy::Fixed);
    m_layout->addSpacerItem(m_openGap);
    auto* open = new QPushButton(tr("Open…"), m_column);
    open->setDefault(true);
    open->setFocusPolicy(Qt::TabFocus);
    open->setToolTip(tr("Open a document (Ctrl+O)"));
    connect(open, &QPushButton::clicked, this, &StartPage::openRequested);
    m_layout->addWidget(open, 0, Qt::AlignLeft);
    m_recentGap = new QSpacerItem(0, 0, QSizePolicy::Minimum, QSizePolicy::Fixed);
    m_layout->addSpacerItem(m_recentGap);

    m_recentTitle = new QLabel(tr("Recent").toUpper(), m_column);
    m_recentTitle->setObjectName(QStringLiteral("section"));
    m_layout->addWidget(m_recentTitle);
    m_recent = new RecentList(m_column);
    m_recent->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_recent->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_recent->setTextElideMode(Qt::ElideMiddle);
    m_recent->setCursor(Qt::PointingHandCursor);
    connect(m_recent, &QListWidget::itemClicked, this,
            [this](QListWidgetItem* item) { emit fileActivated(item->toolTip()); });
    m_layout->addWidget(m_recent);

    m_center = new QGridLayout(this);
    m_center->setRowStretch(0, 1);
    m_center->setRowStretch(2, 1);
    m_center->setColumnStretch(0, 1);
    m_center->setColumnStretch(1, 100);   // the column's full width before any margin
    m_center->setColumnStretch(2, 1);
    m_center->addWidget(m_column, 1, 1);
    setFocusProxy(m_recent);
    scaleUi();
    reload();
}

void StartPage::changeEvent(QEvent* e)
{
    QWidget::changeEvent(e);
    if ((e->type() == QEvent::StyleChange || e->type() == QEvent::FontChange) && m_column) scaleUi();
}

void StartPage::scaleUi()
{
    const ThemeLook& l = look();
    m_column->setMaximumWidth(l.px(460));
    m_layout->setSpacing(l.px(8));
    m_openGap->changeSize(0, l.px(8), QSizePolicy::Minimum, QSizePolicy::Fixed);
    m_recentGap->changeSize(0, l.px(20), QSizePolicy::Minimum, QSizePolicy::Fixed);
    m_layout->invalidate();
    const int margin = l.px(24);
    m_center->setContentsMargins(margin, margin, margin, margin);
    updateRecentHeight();
}

void StartPage::updateRecentHeight()
{
    if (m_recent->count() <= 0) return;
    m_recent->doItemsLayout();
    m_recent->setFixedHeight(m_recent->sizeHintForRow(0) * m_recent->count() + 2);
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
    updateRecentHeight();
}
