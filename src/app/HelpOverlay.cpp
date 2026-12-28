#include "HelpOverlay.h"

#include "omarchy/Theme.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QScrollArea>
#include <QScrollBar>
#include <QVBoxLayout>

#include <algorithm>

namespace {
QLabel* label(const QString& text, const char* name, QWidget* parent)
{
    auto* l = new QLabel(text, parent);
    l->setObjectName(QLatin1String(name));
    l->setTextFormat(Qt::PlainText);
    return l;
}
}

HelpOverlay::HelpOverlay(const QVector<Group>& groups, QWidget* window) : QWidget(window), m_groups(groups)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setFocusPolicy(Qt::StrongFocus);
    window->installEventFilter(this);

    auto* card = new QFrame(this);
    card->setObjectName(QStringLiteral("card"));
    m_card = card;
    const int pad = look().px(24);
    auto* layout = new QVBoxLayout(card);
    layout->setContentsMargins(pad, pad, pad / 2, pad);
    layout->setSpacing(look().px(16));
    auto* top = new QHBoxLayout;
    top->addWidget(label(tr("Keyboard shortcuts"), "heading", card), 1);
    top->addWidget(label(tr("Escape closes"), "dim", card));
    top->addSpacing(pad / 2);
    layout->addLayout(top);
    m_scroll = new QScrollArea(card);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->setFocusPolicy(Qt::NoFocus);
    m_scroll->setWidgetResizable(true);
    layout->addWidget(m_scroll);

    place();
    show();
    raise();
    setFocus();
}

// Fits the card and its number of columns to the window.
void HelpOverlay::place()
{
    const ThemeLook& l = look();
    setGeometry(parentWidget()->rect());
    const int margin = l.px(24);
    const int columnWidth = l.px(400), gap = l.px(40);
    const int available = width() - 2 * margin - l.px(48);
    const int columns = std::clamp((available + gap) / (columnWidth + gap), 1, 3);

    auto* content = new QWidget;
    auto* row = new QHBoxLayout(content);
    row->setContentsMargins(0, 0, l.px(12), 0);
    row->setSpacing(gap);
    int total = 0;
    for (const Group& g : m_groups) total += int(g.shortcuts.size()) + 2;
    qsizetype next = 0;
    int placed = 0;
    for (int c = 0; c < columns; ++c) {
        auto* column = new QVBoxLayout;
        column->setSpacing(l.px(3));
        // In reading order: a column takes groups until it has about its share of the lines.
        while (next < m_groups.size()) {
            const Group& g = m_groups[next];
            const int lines = int(g.shortcuts.size()) + 2;
            if (c < columns - 1 && placed + lines / 2 > total * (c + 1) / columns) break;
            ++next;
            placed += lines;
            column->addWidget(label(g.title.toUpper(), "section", content));
            for (const Shortcut& s : g.shortcuts) {
                auto* line = new QHBoxLayout;
                line->setSpacing(l.px(4));
                line->addWidget(label(s.text, "", content), 1);
                for (qsizetype i = 0; i < s.keys.size(); ++i) {
                    if (i > 0) line->addWidget(label(QStringLiteral("/"), "dim", content));
                    // "Ctrl++" ends in the plus key itself.
                    QStringList caps = s.keys[i].split(QLatin1Char('+'), Qt::SkipEmptyParts);
                    if (s.keys[i].endsWith(QLatin1Char('+'))) caps << QStringLiteral("+");
                    for (const QString& cap : std::as_const(caps)) line->addWidget(label(cap, "key", content));
                }
                column->addLayout(line);
            }
            column->addSpacing(l.px(14));
        }
        column->addStretch();
        row->addLayout(column, 1);
    }
    m_scroll->setWidget(content);   // deletes the one before

    const int w = std::min(width() - 2 * margin, std::max(columns * columnWidth + (columns - 1) * gap,
                                                          content->sizeHint().width()) + l.px(60));
    const int h = std::min(height() - 2 * margin, content->sizeHint().height() + l.px(100));
    m_card->setGeometry((width() - w) / 2, (height() - h) / 2, w, h);
}

bool HelpOverlay::event(QEvent* e)
{
    // The window's shortcuts would act on what is behind the card.
    if (e->type() == QEvent::ShortcutOverride) e->accept();
    return QWidget::event(e);
}

bool HelpOverlay::eventFilter(QObject* watched, QEvent* e)
{
    if (e->type() == QEvent::Resize || e->type() == QEvent::StyleChange) place();
    return QWidget::eventFilter(watched, e);
}

void HelpOverlay::paintEvent(QPaintEvent*)
{
    QPainter(this).fillRect(rect(), QColor(0, 0, 0, 140));
}

void HelpOverlay::keyPressEvent(QKeyEvent* e)
{
    QScrollBar* bar = m_scroll->verticalScrollBar();
    switch (e->key()) {
    case Qt::Key_Escape:
    case Qt::Key_Question:
    case Qt::Key_F1:
    case Qt::Key_Q: close(); break;
    case Qt::Key_Down: bar->setValue(bar->value() + 40); break;
    case Qt::Key_Up: bar->setValue(bar->value() - 40); break;
    case Qt::Key_Space:
    case Qt::Key_PageDown: bar->setValue(bar->value() + bar->pageStep()); break;
    case Qt::Key_PageUp: bar->setValue(bar->value() - bar->pageStep()); break;
    default: break;
    }
}

void HelpOverlay::mousePressEvent(QMouseEvent* e)
{
    if (!m_card->geometry().contains(e->pos())) close();
}
