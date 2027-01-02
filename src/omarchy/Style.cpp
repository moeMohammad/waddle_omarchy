#include "Style.h"

#include "omarchy/Icons.h"
#include "omarchy/Theme.h"

#include <QDialogButtonBox>
#include <QDir>
#include <QMenu>
#include <QPainter>
#include <QStyleOption>

#include <algorithm>

namespace {
const char* messageIcon(QStyle::StandardPixmap pixmap)
{
    switch (pixmap) {
    case QStyle::SP_MessageBoxWarning: return "warning";
    case QStyle::SP_MessageBoxCritical: return "error";
    case QStyle::SP_MessageBoxInformation: return "info";
    case QStyle::SP_MessageBoxQuestion: return "question";
    default: return nullptr;
    }
}
}

OmarchyStyle::OmarchyStyle() : QProxyStyle(QStringLiteral("Fusion")) {}

void OmarchyStyle::polish(QWidget* widget)
{
    QProxyStyle::polish(widget);
    if (!widget) return;
    // Translucent popup surfaces let stylesheet border-radius clip cleanly without dark backing corners.
    if (qobject_cast<QMenu*>(widget) || widget->inherits("QComboBoxPrivateContainer") ||
        widget->inherits("QTipLabel")) {
        if (!widget->isVisible()) widget->setAttribute(Qt::WA_TranslucentBackground, look().radius > 0);
    }
}

void OmarchyStyle::drawPrimitive(PrimitiveElement element, const QStyleOption* option, QPainter* p,
                                 const QWidget* widget) const
{
    const ThemeLook& l = look();
    const bool enabled = option->state & State_Enabled;
    const QColor ink = enabled ? l.foreground : l.line(90);
    const auto arrow = [&](const char* name) {
        const double size = std::min<double>(l.px(12), std::max(option->rect.width(), option->rect.height()));
        QRectF r(0, 0, size, size);
        r.moveCenter(QRectF(option->rect).center());
        drawOmarchyIcon(p, name, r, ink);
    };
    switch (element) {
    case PE_IndicatorArrowDown:
    case PE_IndicatorSpinDown: return arrow("down");
    case PE_IndicatorArrowUp:
    case PE_IndicatorSpinUp: return arrow("up");
    case PE_IndicatorArrowLeft: return arrow("back");
    case PE_IndicatorArrowRight: return arrow("forward");
    case PE_IndicatorBranch:
        if (option->state & State_Children) arrow(option->state & State_Open ? "down" : "forward");
        return;   // no lines between the rows
    case PE_IndicatorTabClose: {
        const qreal inset = std::max(1, l.px(2));
        drawOmarchyIcon(p, "close", QRectF(option->rect).adjusted(inset, inset, -inset, -inset),
                        option->state & State_MouseOver ? l.brightForeground : l.secondary());
        return;
    }
    case PE_FrameFocusRect: return;   // focus shows as an accent border, from the style sheet
    case PE_IndicatorMenuCheckMark:
        if (option->state & (State_On | State_Sunken)) drawOmarchyIcon(p, "check", option->rect, l.accent);
        return;
    case PE_IndicatorCheckBox:
    case PE_IndicatorItemViewItemCheck: {
        const QRectF r = QRectF(option->rect).adjusted(0.5, 0.5, -0.5, -0.5);
        const bool on = option->state & State_On;
        p->save();
        p->setRenderHint(QPainter::Antialiasing, l.radius > 0);
        p->setPen(on ? QPen(Qt::NoPen) : QPen(option->state & State_HasFocus ? l.accent : l.line(102)));
        p->setBrush(on ? QBrush(enabled ? l.accent : l.line(90)) : QBrush(Qt::NoBrush));
        p->drawRoundedRect(on ? QRectF(option->rect) : r, std::min(3, l.radius), std::min(3, l.radius));
        p->restore();
        if (on) drawOmarchyIcon(p, "check", r.adjusted(1, 1, -1, -1), enabled ? l.accentForeground() : l.background);
        return;
    }
    default: QProxyStyle::drawPrimitive(element, option, p, widget);
    }
}

int OmarchyStyle::pixelMetric(PixelMetric metric, const QStyleOption* option, const QWidget* widget) const
{
    switch (metric) {
    case PM_LayoutLeftMargin:
    case PM_LayoutTopMargin:
    case PM_LayoutRightMargin:
    case PM_LayoutBottomMargin: return widget && widget->isWindow() ? look().px(20) : look().px(9);
    case PM_LayoutHorizontalSpacing:
    case PM_LayoutVerticalSpacing: return look().px(10);
    case PM_TabCloseIndicatorWidth:
    case PM_TabCloseIndicatorHeight: return look().px(16);
    default: return QProxyStyle::pixelMetric(metric, option, widget);
    }
}

int OmarchyStyle::styleHint(StyleHint hint, const QStyleOption* option, const QWidget* widget,
                            QStyleHintReturn* returnData) const
{
    switch (hint) {
    case SH_DialogButtonBox_ButtonsHaveIcons:
    case SH_EtchDisabledText:
    case SH_UnderlineShortcut:
    case SH_ComboBox_Popup:
    case SH_Widget_Animation_Duration: return 0;
    case SH_DialogButtonLayout: return QDialogButtonBox::GnomeLayout;   // the main button comes last
    case SH_ToolTip_WakeUpDelay: return 600;
    default: return QProxyStyle::styleHint(hint, option, widget, returnData);
    }
}

QIcon OmarchyStyle::standardIcon(StandardPixmap pixmap, const QStyleOption* option, const QWidget* widget) const
{
    if (const char* name = messageIcon(pixmap)) return omarchyIcon(name);
    if (pixmap == SP_LineEditClearButton) return omarchyIcon("close");
    return QProxyStyle::standardIcon(pixmap, option, widget);
}

QPixmap OmarchyStyle::standardPixmap(StandardPixmap pixmap, const QStyleOption* option, const QWidget* widget) const
{
    const char* name = messageIcon(pixmap);
    if (!name) return QProxyStyle::standardPixmap(pixmap, option, widget);
    const ThemeLook& l = look();
    const qreal dpr = widget ? widget->devicePixelRatioF() : 1;
    QPixmap pm(QSize(l.px(32), l.px(32)) * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    drawOmarchyIcon(&p, name, QRectF(0, 0, l.px(32), l.px(32)),
                    pixmap == SP_MessageBoxWarning ? l.yellow : pixmap == SP_MessageBoxCritical ? l.red : l.accent);
    return pm;
}

// Sizes, fills and borders are those of Folio, Omarchy's file manager.
QString omarchyStyleSheet(const ThemeLook& l, const QString& images)
{
    // New names every time, because Qt caches images by file name. Prune earlier ones first.
    QDir dir(images);
    for (const QString& stale : dir.entryList({QStringLiteral("*.png")}, QDir::Files)) dir.remove(stale);

    static int version = 0;
    ++version;
    const auto image = [&](const char* icon, const char* tag, const QColor& color) {
        QPixmap pm(48, 48);   // drawn at 12 px: sharp up to a scale of 4
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        drawOmarchyIcon(&p, icon, pm.rect(), color);
        p.end();
        const QString path = QStringLiteral("%1/%2%3-%4.png").arg(images, QLatin1String(icon), QLatin1String(tag)).arg(version);
        return pm.save(path) ? QStringLiteral("url(\"%1\")").arg(path) : QStringLiteral("none");
    };
    QString css = QStringLiteral(R"css(
QToolTip { background: @tip; color: @bright; border: 1px solid @line; border-radius: @r; padding: {5}px {9}px; }

QMenu { background: @bg; border: 1px solid @line; border-radius: @R; padding: {4}px; }
QMenu::item { padding: {6}px {28}px {6}px {28}px; border-radius: @r; color: @fg; }
QMenu::item:selected { background: @accentFill; color: @bright; }
QMenu::item:disabled { background: transparent; color: @faint; }
QMenu::separator { height: 1px; background: @line; margin: {4}px {10}px; }
QMenu::indicator { width: {14}px; height: {14}px; left: {8}px; }
QMenu::right-arrow { width: {12}px; height: {12}px; right: {8}px; }

QPushButton { background: @fill; color: @fg; border: 1px solid transparent; border-radius: @r;
              padding: {7}px {16}px; min-width: {56}px; }
QPushButton:hover { background: @hover; }
QPushButton:focus { border-color: @accent; }
QPushButton:disabled { color: @faint; }
QPushButton:default { background: @accent; color: @onAccent; font-weight: 600; }
QPushButton:default:focus { border-color: @bright; }
QPushButton:default:disabled { background: @fill; color: @faint; }

QToolButton { background: transparent; border: none; border-radius: @r; padding: {6}px; color: @fg; }
QToolButton:hover { background: @hover; }
QToolButton:checked { background: @accentFill; color: @accent; }
QToolButton:disabled { color: @faint; }
QToolButton::menu-indicator { image: none; width: 0; }

QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox, QPlainTextEdit, QTextBrowser {
    background: @dark; color: @bright; border: 1px solid @edge; border-radius: @r; padding: {5}px {8}px;
    selection-background-color: @accent; selection-color: @onAccent; }
QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus, QPlainTextEdit:focus { border-color: @accent; }
QLineEdit:disabled, QSpinBox:disabled, QDoubleSpinBox:disabled, QComboBox:disabled { color: @faint; border-color: @line; }
QLineEdit QToolButton { padding: 0; }
QComboBox::drop-down { border: none; width: {24}px; }
QComboBox::down-arrow { image: @downArrow; width: {12}px; height: {12}px; }
QComboBox::down-arrow:disabled { image: @downDisabledArrow; }
QComboBox QLineEdit { background: transparent; border: none; padding: 0; }
QComboBox QAbstractItemView { background: @bg; border: 1px solid @line; border-radius: @R; padding: {4}px; outline: none; }
QComboBox QAbstractItemView::item { padding: {5}px {8}px; border-radius: @r; }
QComboBox QAbstractItemView::item:selected { background: @selected; color: @accent; }
QSpinBox::up-button, QSpinBox::down-button, QDoubleSpinBox::up-button, QDoubleSpinBox::down-button {
    border: none; background: transparent; width: {18}px; }
QSpinBox::up-arrow, QDoubleSpinBox::up-arrow { image: @upArrow; width: {10}px; height: {10}px; }
QSpinBox::up-arrow:disabled, QDoubleSpinBox::up-arrow:disabled { image: @upDisabledArrow; }
QSpinBox::down-arrow, QDoubleSpinBox::down-arrow { image: @downArrow; width: {10}px; height: {10}px; }
QSpinBox::down-arrow:disabled, QDoubleSpinBox::down-arrow:disabled { image: @downDisabledArrow; }
QCheckBox { spacing: {10}px; }
QCheckBox::indicator { width: {18}px; height: {18}px; }

QListView, QTreeView { background: transparent; border: none; outline: none; color: @fg; }
QListView::item, QTreeView::item { padding: {4}px {6}px; border-radius: @r; }
QListView::item:hover, QTreeView::item:hover { background: @fill; }
QListView::item:selected, QTreeView::item:selected { background: @selected; color: @accent; }

QTabWidget::pane { border: none; }
QTabBar { background: transparent; qproperty-drawBase: 0; }
QTabBar::tab { background: transparent; color: @dim; border: none; border-radius: @r; padding: {8}px {12}px; }
QTabBar::tab:hover { background: @fill; color: @fg; }
QTabBar::tab:selected { color: @accent; background: @fill; }
QTabBar QToolButton { background: @bg; }
#sidebar > QTabBar::tab { padding: {8}px {10}px {8}px {14}px; }
#sidebar QTreeView, #sidebar QListView { padding-top: {4}px; }

QScrollBar { background: transparent; border: none; margin: 0; }
QScrollBar:vertical { width: {8}px; }
QScrollBar:horizontal { height: {8}px; }
QScrollBar::handle { background: @handle; border-radius: @bar; margin: 2px; }
QScrollBar::handle:hover, QScrollBar::handle:pressed { background: @handleHover; }
QScrollBar::handle:vertical { min-height: {32}px; }
QScrollBar::handle:horizontal { min-width: {32}px; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
QScrollBar::add-page, QScrollBar::sub-page { background: none; }
QAbstractScrollArea::corner { background: transparent; border: none; }

QSplitter::handle { background: @line; }
QProgressBar { background: @fill; border: none; border-radius: @r; text-align: center; min-height: {18}px; }
QProgressBar::chunk { background: @accent; border-radius: @r; }

#header { border: none; border-bottom: 1px solid @line; }
#headerLine { background: @line; }
#header QLineEdit, #header QComboBox, #header QDoubleSpinBox { background: transparent; border-color: transparent; color: @fg; }
#header QLineEdit:hover, #header QComboBox:hover, #header QDoubleSpinBox:hover { background: @fill; }
#header QLineEdit:focus, #header QComboBox:focus, #header QDoubleSpinBox:focus { background: @dark; border-color: @accent; }
#textBar { border: none; border-top: 1px solid @line; }
#textBar QToolButton { padding: {4}px; }
#textBar QComboBox, #textBar QDoubleSpinBox {
    background: transparent; border-color: transparent; color: @fg; padding: {4}px {6}px; }
#textBar QComboBox:hover, #textBar QDoubleSpinBox:hover { background: @fill; }
#textBar QComboBox:focus, #textBar QDoubleSpinBox:focus { background: @dark; border-color: @accent; }
#textBar QComboBox::drop-down { width: {18}px; }
#textBar QDoubleSpinBox::up-button, #textBar QDoubleSpinBox::down-button { width: {16}px; }
#pageEdit { min-width: {46}px; max-width: {54}px; }
#zoomBox { min-width: {112}px; max-width: {120}px; padding-right: 0; }
#zoomBox QLineEdit { background: transparent; border: none; }
#title { color: @bright; }
#dim { color: @dim; }
#error { color: @red; }
#searchBar { border: none; border-bottom: 1px solid @line; }
#toast { background: @tip; color: @bright; border: 1px solid @line; border-radius: @r; padding: {7}px {11}px; }
#card { background: @bg; border: 1px solid @line; border-radius: @R; }
#markupBar { background: @bg; border: 1px solid @line; border-radius: @R; }
#markupBar QToolButton { border: 1px solid transparent; border-radius: @r; padding: {4}px; }
#markupBar QToolButton:hover { background: @hover; }
#markupBar QToolButton:checked { background: @accentFill; border-color: @accent; }
#markupBar #removeMarkup { padding: {4}px {8}px; }
#heading { color: @bright; font-size: {16}px; font-weight: 600; }
#section { color: @dim; font-size: {11}px; letter-spacing: 1.3px; }
#key { color: @accent; background: @fill; border: 1px solid @edge; border-radius: @r; font-size: {12}px; padding: 1px {7}px; }
)css");
    const auto rgba = [](const QColor& c) {
        return QStringLiteral("rgba(%1,%2,%3,%4)").arg(c.red()).arg(c.green()).arg(c.blue()).arg(c.alpha());
    };
    QColor accentFill = l.accent;
    accentFill.setAlpha(46);
    QColor selected = l.accent;
    selected.setAlpha(41);
    const QColor faint = l.line(90);
    // Longer names first where one starts with another.
    const std::pair<const char*, QString> names[] = {
        {"@downDisabledArrow", image("down", "-disabled", faint)},
        {"@upDisabledArrow", image("up", "-disabled", faint)},
        {"@downArrow", image("down", "", l.foreground)},
        {"@upArrow", image("up", "", l.foreground)},
        {"@accentFill", rgba(accentFill)},
        {"@accent", l.accent.name()},
        {"@onAccent", l.accentForeground().name()},
        {"@bright", l.brightForeground.name()},
        {"@selected", rgba(selected)},
        {"@handleHover", rgba(l.line(128))},
        {"@handle", rgba(l.line(72))},
        {"@hover", rgba(l.line(26))},
        {"@faint", rgba(faint)},
        {"@fill", rgba(l.line(13))},
        {"@line", rgba(l.line())},
        {"@edge", rgba(l.line(46))},
        {"@tip", l.light ? l.darkBackground.name() : l.lighterBackground.name()},
        {"@dark", l.darkBackground.name()},
        {"@red", l.red.name()},
        {"@dim", l.secondary().name()},
        {"@bar", QStringLiteral("%1px").arg(std::min(2, l.radius))},
        {"@bg", l.background.name()},
        {"@fg", l.foreground.name()},
        {"@R", QStringLiteral("%1px").arg(l.radius)},
        {"@r", QStringLiteral("%1px").arg(l.smallRadius())},
    };
    for (const auto& [name, value] : names) css.replace(QLatin1String(name), value);
    // {n}: n pixels at the default text size.
    QString out;
    for (qsizetype i = 0; i < css.size(); ++i) {
        const qsizetype end = css[i] == QLatin1Char('{') ? css.indexOf(QLatin1Char('}'), i) : -1;
        bool ok = false;
        const int n = end < 0 ? 0 : css.mid(i + 1, end - i - 1).toInt(&ok);
        if (ok) {
            out += QString::number(l.px(n));
            i = end;
        } else {
            out += css[i];
        }
    }
    return out;
}
