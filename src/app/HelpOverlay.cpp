#include "HelpOverlay.h"

#include "omarchy/Theme.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpacerItem>
#include <QVBoxLayout>

#include <algorithm>
#include <limits>

namespace {
QLabel* label(const QString& text, const char* name, QWidget* parent)
{
    auto* l = new QLabel(text, parent);
    l->setObjectName(QLatin1String(name));
    l->setTextFormat(Qt::PlainText);
    return l;
}

QColor mixColor(const QColor& a, const QColor& b, double t)
{
    return QColor::fromRgbF(float(a.redF() * (1 - t) + b.redF() * t), float(a.greenF() * (1 - t) + b.greenF() * t),
                            float(a.blueF() * (1 - t) + b.blueF() * t));
}

// Finds contiguous split boundaries for `weights` into `columns` columns minimizing the tallest column.
QVector<qsizetype> balanceColumns(const QVector<int>& weights, int columns)
{
    const qsizetype n = weights.size();
    QVector<int> prefix(n + 1, 0);
    for (qsizetype i = 0; i < n; ++i) prefix[i + 1] = prefix[i] + weights[i];
    if (columns <= 1 || n <= 1) return {n};
    if (columns == 2) {
        qsizetype bestSplit = n;
        int bestMax = std::numeric_limits<int>::max();
        for (qsizetype a = 1; a < n; ++a) {
            const int m = std::max(prefix[a], prefix[n] - prefix[a]);
            if (m < bestMax) {
                bestMax = m;
                bestSplit = a;
            }
        }
        return {bestSplit, n};
    }
    qsizetype bestA = n, bestB = n;
    int bestMax = std::numeric_limits<int>::max();
    for (qsizetype a = 1; a < n; ++a) {
        for (qsizetype b = a + 1; b < n; ++b) {
            const int m = std::max({prefix[a], prefix[b] - prefix[a], prefix[n] - prefix[b]});
            if (m < bestMax) {
                bestMax = m;
                bestA = a;
                bestB = b;
            }
        }
    }
    if (bestA == n) return balanceColumns(weights, 2);
    return {bestA, bestB, n};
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
    m_cardLayout = new QVBoxLayout(card);
    auto* top = new QHBoxLayout;
    top->addWidget(label(tr("Keyboard shortcuts"), "heading", card), 1);
    top->addWidget(label(tr("Escape closes"), "dim", card));
    m_topSpacer = new QSpacerItem(0, 0, QSizePolicy::Fixed, QSizePolicy::Minimum);
    top->addSpacerItem(m_topSpacer);
    m_cardLayout->addLayout(top);
    m_scroll = new QScrollArea(card);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->setFocusPolicy(Qt::NoFocus);
    m_scroll->setWidgetResizable(true);
    m_cardLayout->addWidget(m_scroll);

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
    const int pad = l.px(24);
    m_cardLayout->setContentsMargins(pad, pad, pad / 2, pad);
    m_cardLayout->setSpacing(l.px(16));
    m_topSpacer->changeSize(pad / 2, 0, QSizePolicy::Fixed, QSizePolicy::Minimum);
    m_cardLayout->invalidate();

    const int margin = l.px(24);
    const int columnWidth = l.px(400), gap = l.px(40);
    const int available = width() - 2 * margin - l.px(48);
    const int columns = std::clamp((available + gap) / (columnWidth + gap), 1, 3);

    auto* content = new QWidget;
    auto* row = new QHBoxLayout(content);
    row->setContentsMargins(0, 0, l.px(12), 0);
    row->setSpacing(gap);
    QVector<int> weights;
    weights.reserve(m_groups.size());
    for (const Group& g : m_groups) weights.append(int(g.shortcuts.size()) + 2);
    const QVector<qsizetype> ends = balanceColumns(weights, columns);
    qsizetype next = 0;
    for (const qsizetype end : ends) {
        auto* column = new QVBoxLayout;
        column->setSpacing(l.px(3));
        while (next < end) {
            const Group& g = m_groups[next++];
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
            if (next < end) column->addSpacing(l.px(14));
        }
        column->addStretch();
        row->addLayout(column, 1);
    }
    m_scroll->setWidget(content);   // deletes the one before

    const int usedCols = int(ends.size());
    const int w = std::min(width() - 2 * margin, std::max(usedCols * columnWidth + (usedCols - 1) * gap,
                                                          content->sizeHint().width()) + l.px(60));
    const int h = std::min(height() - 2 * margin, content->sizeHint().height() + l.px(100));
    m_card->setGeometry((width() - w) / 2, (height() - h) / 2, w, h);
}

bool HelpOverlay::event(QEvent* e)
{
    // The window's shortcuts would act on what is behind the card, except Quit (Ctrl+Q).
    if (e->type() == QEvent::ShortcutOverride) {
        auto* ke = static_cast<QKeyEvent*>(e);
        if (!(ke->key() == Qt::Key_Q && (ke->modifiers() & Qt::ControlModifier))) e->accept();
    }
    return QWidget::event(e);
}

bool HelpOverlay::eventFilter(QObject* watched, QEvent* e)
{
    if (e->type() == QEvent::Resize || e->type() == QEvent::StyleChange) place();
    else if (e->type() == QEvent::PaletteChange) update();
    return QWidget::eventFilter(watched, e);
}

void HelpOverlay::paintEvent(QPaintEvent*)
{
    const ThemeLook& l = look();
    QColor scrim = l.light ? mixColor(l.darkBackground, l.foreground, 0.22) : l.darkBackground;
    scrim.setAlpha(l.light ? 160 : 175);
    QPainter(this).fillRect(rect(), scrim);
}

void HelpOverlay::keyPressEvent(QKeyEvent* e)
{
    QScrollBar* bar = m_scroll->verticalScrollBar();
    const int step = look().px(40);
    switch (e->key()) {
    case Qt::Key_Escape:
    case Qt::Key_Question:
    case Qt::Key_F1: close(); break;
    case Qt::Key_Q:
        if (e->modifiers() & Qt::ControlModifier) {
            QWidget::keyPressEvent(e);
            return;
        }
        close();
        break;
    case Qt::Key_Down: bar->setValue(bar->value() + step); break;
    case Qt::Key_Up: bar->setValue(bar->value() - step); break;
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
