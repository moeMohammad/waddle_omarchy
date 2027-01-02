#include "MarkupBar.h"

#include "omarchy/Icons.h"
#include "omarchy/Theme.h"

#include <QEvent>
#include <QHBoxLayout>
#include <QIcon>
#include <QPainter>
#include <QPixmap>
#include <QSpacerItem>
#include <QToolButton>

#include <algorithm>

namespace {
struct Choice {
    QRgb color;
    const char* name;
};
constexpr Choice kColors[] = {
    {0xffffeb3b, QT_TRANSLATE_NOOP("MarkupBar", "Yellow")}, {0xffa5e65a, QT_TRANSLATE_NOOP("MarkupBar", "Green")},
    {0xff7fdbff, QT_TRANSLATE_NOOP("MarkupBar", "Blue")},   {0xffff9ec4, QT_TRANSLATE_NOOP("MarkupBar", "Pink")},
    {0xffffb74d, QT_TRANSLATE_NOOP("MarkupBar", "Orange")}, {0xffe53935, QT_TRANSLATE_NOOP("MarkupBar", "Red")},
};

QIcon dot(const QColor& color, const QColor& edge, int size, qreal dpr)
{
    QPixmap pm(QSize(size, size) * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(edge, 1));
    p.setBrush(color);
    const double inset = std::max(1.5, size * 0.1);
    p.drawEllipse(QRectF(inset, inset, size - 2 * inset, size - 2 * inset));
    return QIcon(pm);
}
}

MarkupBar::MarkupBar(QWidget* parent) : QFrame(parent)
{
    setObjectName(QStringLiteral("markupBar"));
    setAttribute(Qt::WA_StyledBackground);
    setFrameShape(QFrame::NoFrame);
    setCursor(Qt::ArrowCursor);

    m_row = new QHBoxLayout(this);
    m_row->setSizeConstraint(QLayout::SetFixedSize);
    for (const Choice& c : kColors) {
        auto* b = new QToolButton(this);
        b->setAutoRaise(true);
        b->setCheckable(true);
        b->setFocusPolicy(Qt::NoFocus);   // the page keeps it, so that Delete and Esc still work
        b->setToolTip(tr(c.name));
        b->setAccessibleName(tr(c.name));
        connect(b, &QToolButton::clicked, this, [this, color = QColor(c.color)] { emit colorChosen(color); });
        m_row->addWidget(b);
        m_colors.append(b);
    }

    m_gap = new QSpacerItem(look().px(4), 0, QSizePolicy::Fixed, QSizePolicy::Minimum);
    m_row->addSpacerItem(m_gap);

    m_remove = new QToolButton(this);
    m_remove->setObjectName(QStringLiteral("removeMarkup"));
    m_remove->setAutoRaise(true);
    m_remove->setFocusPolicy(Qt::NoFocus);
    m_remove->setIcon(omarchyIcon("trash"));
    m_remove->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    connect(m_remove, &QToolButton::clicked, this, &MarkupBar::removeClicked);
    m_row->addWidget(m_remove);

    scaleUi();
}

void MarkupBar::setMarkup(const QString& removeText, const QColor& color)
{
    m_remove->setText(removeText);
    m_remove->setAccessibleName(removeText);
    m_remove->setToolTip(tr("%1 (Delete)").arg(removeText));
    m_remove->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    for (int i = 0; i < m_colors.size(); ++i) m_colors[i]->setChecked(QColor(kColors[i].color).rgb() == color.rgb());
    m_row->invalidate();
    adjustSize();
}

void MarkupBar::fitWidth(int maxWidth)
{
    m_remove->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_row->invalidate();
    if (maxWidth > 0 && sizeHint().width() > maxWidth) {
        m_remove->setToolButtonStyle(Qt::ToolButtonIconOnly);
        m_row->invalidate();
    }
    adjustSize();
}

bool MarkupBar::event(QEvent* e)
{
    if (e->type() == QEvent::DevicePixelRatioChange && m_remove) scaleUi();
    return QFrame::event(e);
}

void MarkupBar::changeEvent(QEvent* e)
{
    QFrame::changeEvent(e);
    if (!m_remove) return;
    switch (e->type()) {
    case QEvent::StyleChange:
    case QEvent::FontChange:
    case QEvent::PaletteChange:
    case QEvent::ApplicationPaletteChange: scaleUi(); break;
    default: break;
    }
}

void MarkupBar::scaleUi()
{
    const ThemeLook& l = look();
    m_row->setContentsMargins(l.px(4), l.px(3), l.px(4), l.px(3));
    m_row->setSpacing(l.px(2));
    m_gap->changeSize(l.px(4), 0, QSizePolicy::Fixed, QSizePolicy::Minimum);
    m_row->invalidate();

    const int dotSize = l.px(16);
    const QColor edge = l.line(128);
    const qreal dpr = devicePixelRatioF();
    for (int i = 0; i < m_colors.size(); ++i) {
        m_colors[i]->setIconSize(QSize(dotSize, dotSize));
        m_colors[i]->setIcon(dot(QColor(kColors[i].color), edge, dotSize, dpr));
    }
    const int iconSize = l.px(16);
    m_remove->setIconSize(QSize(iconSize, iconSize));
    adjustSize();
}
