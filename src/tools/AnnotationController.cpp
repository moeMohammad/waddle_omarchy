#include "AnnotationController.h"

#include "MarkupBar.h"
#include "StrokeSmoother.h"
#include "omarchy/Theme.h"
#include "render/RenderQueue.h"
#include "view/DocumentView.h"

#include <QApplication>
#include <QColorDialog>
#include <QDialog>
#include <QDialogButtonBox>
#include <QInputDialog>
#include <QKeyEvent>
#include <QMessageBox>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QTextEdit>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <utility>

AnnotationController::AnnotationController(std::shared_ptr<Document> doc, DocumentView* view)
    : QObject(view), m_doc(std::move(doc)), m_view(view)
{
    connect(view->verticalScrollBar(), &QScrollBar::valueChanged, this, &AnnotationController::positionEditor);
    connect(view->horizontalScrollBar(), &QScrollBar::valueChanged, this, &AnnotationController::positionEditor);
    connect(view, &DocumentView::zoomChanged, this, &AnnotationController::positionEditor);
}

namespace {
MarkupKind markupKind(ToolMode tool)
{
    return tool == ToolMode::Highlight ? MarkupKind::Highlight
         : tool == ToolMode::Underline ? MarkupKind::Underline
                                       : MarkupKind::StrikeOut;
}

// As pdf-appearance.c in MuPDF draws them.
QPainterPath markupPath(MarkupKind kind, const QuadF& q)
{
    if (kind != MarkupKind::Highlight) {
        const double up = kind == MarkupKind::Underline ? 1 / 7.0 : 3 / 7.0;
        QPainterPath line(q.ll + (q.ul - q.ll) * up);
        line.lineTo(q.lr + (q.ur - q.lr) * up);
        return line;
    }
    const QLineF base(q.ll, q.lr);
    const QPointF along = base.length() > 0 ? (q.lr - q.ll) / base.length() : QPointF(1, 0);
    const QPointF out = along * (QLineF(q.ll, q.ul).length() / 4.2425);
    const QPointF left = (q.ul - q.ll) / 4.2425, right = (q.ur - q.lr) / 4.2425;
    QPainterPath path(q.ll);   // with round ends
    path.cubicTo(q.ll - out + left, q.ul - out - left, q.ul);
    path.lineTo(q.ur);
    path.cubicTo(q.ur + out - right, q.lr + out + right, q.lr);
    path.closeSubpath();
    return path;
}

// As fz_invert_pixmap_luminance does to the page.
QColor invertLuminance(const QColor& c)
{
    const int y = 259 - ((39336 * c.red() + 76884 * c.green() + 14900 * c.blue() + 32768) >> 16);
    const auto shifted = [y](int v) { return std::clamp(v + y, 0, 255); };
    return QColor(shifted(c.red()), shifted(c.green()), shifted(c.blue()));
}

// As fz_invert_pixmap_luminance followed by fz_tint_pixmap does to the page.
QColor onDarkPage(const QColor& c)
{
    const QColor inv = invertLuminance(c);
    const QColor paper = RenderQueue::darkPaper();
    const QColor ink = RenderQueue::darkInk();
    const auto tinted = [](int v, int p, int k) {
        return std::clamp(p + fz_mul255(v, k - p), 0, 255);
    };
    return QColor(tinted(inv.red(), paper.red(), ink.red()),
                  tinted(inv.green(), paper.green(), ink.green()),
                  tinted(inv.blue(), paper.blue(), ink.blue()));
}

// Color X such that Screen(paper, X) == onDarkPage(c), matching multiply + invert + tint.
QColor highlightOnDarkPage(const QColor& c)
{
    const QColor inv = invertLuminance(c);
    const QColor paper = RenderQueue::darkPaper();
    const QColor ink = RenderQueue::darkInk();
    const auto channel = [](int v, int p, int k) {
        const int denom = std::max(1, 255 - p);
        return std::clamp(int(std::lround(double(v) * (k - p) / denom)), 0, 255);
    };
    return QColor(channel(inv.red(), paper.red(), ink.red()),
                  channel(inv.green(), paper.green(), ink.green()),
                  channel(inv.blue(), paper.blue(), ink.blue()));
}

void reportFailure(QWidget* parent, Document* doc)
{
    QMessageBox::warning(parent, QObject::tr("Annotation failed"),
                         QObject::tr("The annotation could not be saved in the document:\n%1").arg(doc->lastError()));
}
}

// ---------------------------------------------------------------- markup & notes

bool AnnotationController::addMarkup(ToolMode tool, const QVector<PageQuads>& parts, bool replaceLast)
{
    if (parts.isEmpty() || !m_doc->isPdf()) return false;
    if (!m_doc->addMarkup(parts, markupKind(tool), ToolOptions::instance().color(tool), replaceLast)) {
        reportFailure(m_view, m_doc.get());
        return false;
    }
    for (const PageQuads& part : parts) {
        const quint64 version = m_doc->pageVersion(part.page);
        if (replaceLast)
            m_recent.removeIf([=](const Recent& r) { return r.page == part.page && r.version + 1 == version; });
        for (const QuadF& q : part.quads) m_recent.append(markupLook(tool, part.page, q));
    }
    return true;
}

AnnotationController::Recent AnnotationController::markupLook(ToolMode tool, int page, const QuadF& quad) const
{
    const MarkupKind kind = markupKind(tool);
    const double width = kind == MarkupKind::Highlight ? 0 : QLineF(quad.ll, quad.ul).length() / 16;
    return {page, m_doc->pageVersion(page), markupPath(kind, quad), ToolOptions::instance().color(tool), width, Qt::FlatCap};
}

void AnnotationController::paintMarkup(QPainter& p, ToolMode tool, int page, const QVector<QuadF>& quads) const
{
    for (const QuadF& q : quads) {
        if (tool != ToolMode::Highlight) {   // a line alone hardly shows which text it is
            QColor tint = ToolOptions::instance().color(tool);
            tint.setAlpha(45);
            p.setPen(Qt::NoPen);
            p.setBrush(tint);
            p.drawPolygon(m_view->pageTransform(page).map(q.polygon()));
        }
        paintMark(p, markupLook(tool, page, q));
    }
}

bool AnnotationController::isMarkup(int page, int index) const
{
    for (const AnnotInfo& a : m_doc->annotations(page))
        if (a.index == index) return isTextMarkup(a.type);
    return false;
}

QString AnnotationController::removeText(int type)
{
    switch (type) {
    case PDF_ANNOT_HIGHLIGHT: return tr("Remove Highlight");
    case PDF_ANNOT_UNDERLINE:
    case PDF_ANNOT_SQUIGGLY: return tr("Remove Underline");
    case PDF_ANNOT_STRIKE_OUT: return tr("Remove Strike-out");
    default: return tr("Delete Annotation");
    }
}

void AnnotationController::openMarkup(int page, int index, QPointF pt)
{
    selectAnnotation(page, index);
    if (!isTextMarkup(m_selInfo.type)) return;
    if (!m_markupBar) {
        m_markupBar = new MarkupBar(m_view->viewport());
        m_markupBar->installEventFilter(this);
        connect(m_markupBar, &MarkupBar::removeClicked, this, &AnnotationController::deleteSelected);
        connect(m_markupBar, &MarkupBar::colorChosen, this, [this](const QColor& color) {
            const int page = m_selPage, index = m_selInfo.index;
            if (!m_doc->setAnnotColor(page, index, color)) return reportFailure(m_view, m_doc.get());
            clearRecent(page);
            openMarkup(page, index, m_markupPos);
        });
    }
    m_markupPos = pt;
    m_markupBar->setMarkup(removeText(m_selInfo.type), m_selInfo.color);
    m_markupBar->show();
    m_markupBar->adjustSize();
    positionMarkupBar();
    m_markupBar->raise();
}

void AnnotationController::positionMarkupBar()
{
    if (!m_markupBar || m_selPage < 0 || m_positioningBar) return;
    m_positioningBar = true;
    const int pad = look().px(4);
    const QRect room = m_view->viewport()->rect().adjusted(pad, pad, -pad, -pad);
    m_markupBar->fitWidth(room.width());
    const QRectF click = m_view->pageRectToView(m_selPage, QRectF(m_markupPos, QSizeF()));
    const QSize size = m_markupBar->size();
    const int away = look().px(16);   // leaves the line that was clicked in view
    int y = qRound(click.top()) - away - size.height();
    if (y < room.top()) y = qRound(click.top()) + away;
    const int x = std::clamp(qRound(click.left()) - size.width() / 2, room.left(),
                             std::max(room.left(), room.right() + 1 - size.width()));
    m_markupBar->move(x, y);
    m_positioningBar = false;
}

void AnnotationController::createNote(int page, QPointF pt)
{
    if (!m_doc->isPdf()) return;
    QString text;
    bool del = false;
    if (!editTextDialog(tr("New Note"), &text, &del) || text.trimmed().isEmpty()) return;
    // Center the 20×20 pt icon on the click.
    if (!m_doc->addNote(page, pt - QPointF(10, 10), text, ToolOptions::instance().color(ToolMode::Note)))
        reportFailure(m_view, m_doc.get());
}

bool AnnotationController::editTextDialog(const QString& title, QString* text, bool* deleteRequested)
{
    QDialog dlg(m_view);
    dlg.setWindowTitle(title);
    auto* layout = new QVBoxLayout(&dlg);
    auto* edit = new QPlainTextEdit(*text, &dlg);
    edit->setMinimumSize(look().px(360), look().px(180));
    layout->addWidget(edit);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dlg);
    QPushButton* delButton = nullptr;
    if (!text->isEmpty()) delButton = buttons->addButton(tr("Delete"), QDialogButtonBox::DestructiveRole);
    layout->addWidget(buttons);
    *deleteRequested = false;
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (delButton)
        connect(delButton, &QPushButton::clicked, &dlg, [&] {
            *deleteRequested = true;
            dlg.accept();
        });
    edit->setFocus();
    if (dlg.exec() != QDialog::Accepted) return false;
    *text = edit->toPlainText();
    return true;
}

void AnnotationController::editSelectedNote()
{
    if (!hasSelection()) return;
    QString text = m_selInfo.contents;
    bool del = false;
    const QString title = m_selInfo.type == PDF_ANNOT_FREE_TEXT ? tr("Edit Text Box") : tr("Edit Note");
    if (!editTextDialog(title, &text, &del)) return;
    if (del) return deleteSelected();
    if (text == m_selInfo.contents) return;
    const int page = m_selPage, index = m_selInfo.index;
    if (!m_doc->setAnnotContents(page, index, text)) reportFailure(m_view, m_doc.get());
    selectAnnotation(page, index);   // refresh bounds/contents
}

// ---------------------------------------------------------------- text boxes

void AnnotationController::beginTextBox(int page, QPointF pt)
{
    commitTextBox();
    m_boxPage = page;
    m_boxStart = m_boxEnd = pt;
    m_boxDragging = true;
    emit changed();
}

void AnnotationController::updateTextBox(QPointF pt)
{
    m_boxEnd = pt;
    emit changed();
}

void AnnotationController::endTextBox()
{
    m_boxDragging = false;
    QRectF r = QRectF(m_boxStart, m_boxEnd).normalized();
    const double fs = ToolOptions::instance().fontSize;
    if (r.width() < 10 || r.height() < 6) r = QRectF(m_boxStart, QSizeF(fs * 16, fs * 2.2));   // a click
    // Keep it on the page.
    const QRectF b = m_doc->pageBounds(m_boxPage);
    r.moveLeft(std::clamp(r.left(), b.left(), std::max(b.left(), b.right() - r.width())));
    r.moveTop(std::clamp(r.top(), b.top(), std::max(b.top(), b.bottom() - r.height())));
    m_boxRect = r;

    auto* ed = new QTextEdit(m_view->viewport());
    ed->setAcceptRichText(false);
    ed->setFrameShape(QFrame::Box);
    ed->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    ed->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    ed->document()->setDocumentMargin(1);
    QPalette pal = ed->palette();
    pal.setColor(QPalette::Base, QColor(255, 255, 255, 230));
    pal.setColor(QPalette::Text, ToolOptions::instance().color(ToolMode::FreeText));
    pal.setColor(QPalette::PlaceholderText, QColor(90, 90, 90));
    ed->setPalette(pal);
    ed->setPlaceholderText(tr("Type, then click outside or press Ctrl+Enter"));
    ed->installEventFilter(this);
    m_editor = ed;
    positionEditor();
    ed->show();
    ed->setFocus();
    emit changed();
    emit textBoxEditingChanged();
}

void AnnotationController::positionEditor()
{
    if (m_markupBar && m_markupBar->isVisible()) positionMarkupBar();
    if (!m_editor) return;
    const QRectF v = m_view->pageRectToView(m_boxPage, m_boxRect);
    m_editor->setGeometry(v.toAlignedRect());
    QFont f(QStringLiteral("Helvetica"));
    f.setStyleHint(QFont::SansSerif);
    f.setPixelSize(std::max(4, int(std::round(ToolOptions::instance().fontSize * m_view->logicalScale()))));
    m_editor->setFont(f);
}

void AnnotationController::commitTextBox()
{
    if (!m_editor) return;
    const QString text = m_editor->toPlainText();
    cancelTextBox();   // closes the editor
    if (!text.trimmed().isEmpty()) {
        if (!m_doc->addFreeText(m_boxPage, m_boxRect, text, float(ToolOptions::instance().fontSize),
                                ToolOptions::instance().color(ToolMode::FreeText)))
            reportFailure(m_view, m_doc.get());
    }
}

void AnnotationController::cancelTextBox()
{
    if (!m_editor) return;
    QTextEdit* ed = m_editor;
    m_editor.clear();   // guard against re-entry via focus-out
    ed->removeEventFilter(this);
    // Already false when the focus is moving to another field, which keeps it.
    const bool hadFocus = ed->window()->focusWidget() == ed;
    ed->hide();
    ed->deleteLater();
    if (hadFocus) m_view->setFocus();
    emit changed();
    emit textBoxEditingChanged();
}

bool AnnotationController::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_markupBar && event->type() == QEvent::Resize && m_markupBar->isVisible() && !m_positioningBar)
        positionMarkupBar();
    if (watched == m_editor) {
        if (event->type() == QEvent::FocusOut) {
            const QWidget* popup = QApplication::activePopupWidget();
            const QWidget* owner = popup ? popup->parentWidget() : nullptr;
            const bool ownMenu = owner && (owner == m_editor || m_editor->isAncestorOf(owner));
            if (!ownMenu) commitTextBox();
        } else if (event->type() == QEvent::KeyPress) {
            auto* ke = static_cast<QKeyEvent*>(event);
            if (ke->key() == Qt::Key_Escape) {
                cancelTextBox();
                return true;
            }
            if ((ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter) && (ke->modifiers() & Qt::ControlModifier)) {
                commitTextBox();
                return true;
            }
        }
    }
    return QObject::eventFilter(watched, event);
}

// ---------------------------------------------------------------- pen

void AnnotationController::beginStroke(int page, QPointF pt, double pressure)
{
    if (!m_doc->isPdf()) return;
    m_strokePage = page;
    m_stroke = {pt};
    m_line.clear();
    m_pressureSum = pressure;
    updateLine();
}

void AnnotationController::extendStroke(QPointF pt, double pressure)
{
    if (m_strokePage < 0) return;
    const QRectF b = m_doc->pageBounds(m_strokePage);
    pt.setX(std::clamp(pt.x(), b.left(), b.right()));
    pt.setY(std::clamp(pt.y(), b.top(), b.bottom()));
    if (QLineF(pt, m_stroke.last()).length() * m_view->logicalScale() < 0.5) return;   // drop near-duplicate points
    m_stroke.append(pt);
    m_pressureSum += pressure;
    updateLine();
}

// PDF ink has one width per annotation: use the average pressure.
double AnnotationController::strokeWidth() const
{
    const double avg = m_pressureSum / m_stroke.size();
    return ToolOptions::instance().penWidth * std::clamp(avg * 2, 0.3, 2.0);
}

// Repaints only where the line is different now. The whole view would take
// too long for a fast pen on a big screen.
void AnnotationController::updateLine()
{
    const QVector<QPointF> before = std::exchange(m_line, smoothStroke(m_stroke, 1 / m_view->logicalScale()));
    const double oldWidth = std::exchange(m_lineWidth, strokeWidth());
    qsizetype same = 0;
    if (std::abs(oldWidth - m_lineWidth) * m_view->logicalScale() < 0.05) {
        m_lineWidth = oldWidth;
        const auto isSame = [](QPointF a, QPointF b) { return (a - b).manhattanLength() < 1e-6; };
        while (same < before.size() && same < m_line.size() && isSame(before[same], m_line[same])) ++same;
    }
    QPolygonF changed;
    for (const auto* line : {&before, &std::as_const(m_line)})
        changed += QPolygonF(line->mid(std::max<qsizetype>(same - 1, 0)));
    m_view->viewport()->update(viewBounds(changed.boundingRect(), std::max(oldWidth, m_lineWidth)));
}

// Where a line within `points` of the stroke's page can leave ink.
QRect AnnotationController::viewBounds(const QRectF& points, double width) const
{
    const double margin = std::max(1.0, width * m_view->logicalScale()) / 2 + 2;
    return m_view->pageRectToView(m_strokePage, points).adjusted(-margin, -margin, margin, margin).toAlignedRect();
}

void AnnotationController::endStroke()
{
    if (m_strokePage < 0) return;
    const int page = m_strokePage;
    const double width = strokeWidth();
    const QColor color = ToolOptions::instance().color(ToolMode::Pen);
    QVector<QPointF> pts = simplifiedStroke(m_line, std::min(0.05 / m_view->logicalScale(), 0.02));
    if (pts.size() == 1) pts.append(pts.first() + QPointF(0.1, 0.1));   // a dot
    m_strokePage = -1;
    m_stroke.clear();
    m_line.clear();
    if (m_doc->addInk(page, {pts}, float(width), color)) {
        QPainterPath path;
        path.addPolygon(QPolygonF(pts));
        m_recent.append({page, m_doc->pageVersion(page), path, color, width});
    } else {
        reportFailure(m_view, m_doc.get());
    }
    emit changed();
}

void AnnotationController::cancelStroke()
{
    if (m_strokePage < 0) return;
    m_strokePage = -1;
    m_stroke.clear();
    m_line.clear();
    emit changed();
}

// ---------------------------------------------------------------- eraser

void AnnotationController::eraseAt(int page, QPointF pt, double tolerance)
{
    const int hit = m_doc->annotationAt(page, pt, float(tolerance));
    if (hit < 0) return;
    if (m_selPage == page) clearSelection();
    // No message box: this runs on every mouse move of a drag.
    if (m_doc->deleteAnnot(page, hit))
        clearRecent(page);
    else
        emit m_view->statusMessage(tr("The annotation could not be deleted: %1").arg(m_doc->lastError()));
}

// ---------------------------------------------------------------- selection / move / delete

void AnnotationController::selectAnnotation(int page, int index)
{
    m_selPage = -1;
    m_selInfo = {};
    m_moving = false;
    m_moveDelta = {};
    if (m_markupBar) m_markupBar->hide();
    if (page >= 0 && index >= 0) {
        for (const AnnotInfo& a : m_doc->annotations(page)) {
            if (a.index != index) continue;
            m_selPage = page;
            m_selInfo = a;
        }
    }
    emit changed();
}

void AnnotationController::clearSelection()
{
    if (!hasSelection()) return;
    selectAnnotation(-1, -1);
}

void AnnotationController::deleteSelected()
{
    if (!hasSelection()) return;
    const int page = m_selPage, index = m_selInfo.index;
    clearSelection();
    if (m_doc->deleteAnnot(page, index)) clearRecent(page);
    else reportFailure(m_view, m_doc.get());
}

void AnnotationController::changeSelectedColor()
{
    if (!hasSelection()) return;
    const int page = m_selPage, index = m_selInfo.index;
    const QColor c = QColorDialog::getColor(m_selInfo.color, m_view, tr("Annotation Color"));
    if (!c.isValid()) return;
    if (m_doc->setAnnotColor(page, index, c)) clearRecent(page);
    else reportFailure(m_view, m_doc.get());
    selectAnnotation(page, index);   // refresh bounds and values
}

void AnnotationController::changeSelectedLineWidth()
{
    if (!hasSelection()) return;
    const int page = m_selPage, index = m_selInfo.index;
    bool ok = false;
    const double w = QInputDialog::getDouble(m_view, tr("Line Width"), tr("Width in points:"), m_selInfo.lineWidth,
                                             0.25, 48, 2, &ok);
    if (!ok) return;
    if (m_doc->setAnnotLineWidth(page, index, float(w))) clearRecent(page);
    else reportFailure(m_view, m_doc.get());
    selectAnnotation(page, index);
}

void AnnotationController::changeSelectedFontSize()
{
    if (!hasSelection()) return;
    const int page = m_selPage, index = m_selInfo.index;
    bool ok = false;
    const double s = QInputDialog::getDouble(m_view, tr("Font Size"), tr("Size in points:"), m_selInfo.fontSize,
                                             4, 96, 1, &ok);
    if (!ok) return;
    if (!m_doc->setAnnotFontSize(page, index, float(s))) reportFailure(m_view, m_doc.get());
    selectAnnotation(page, index);
}

void AnnotationController::beginMove(QPointF pt)
{
    m_moving = true;
    m_moveStart = pt;
    m_moveDelta = {};
}

void AnnotationController::updateMove(QPointF pt)
{
    if (!m_moving) return;
    m_moveDelta = pt - m_moveStart;
    if (m_markupBar && m_moveDelta.manhattanLength() >= 0.5) m_markupBar->hide();
    emit changed();
}

void AnnotationController::endMove()
{
    if (!m_moving) return;
    m_moving = false;
    const QPointF d = m_moveDelta;
    m_moveDelta = {};
    if (d.manhattanLength() < 0.5) {   // just a click on the selected annotation
        if (m_selInfo.type == PDF_ANNOT_TEXT) editSelectedNote();
        emit changed();
        return;
    }
    const int page = m_selPage, index = m_selInfo.index;
    if (m_doc->moveAnnot(page, index, d)) clearRecent(page);
    else reportFailure(m_view, m_doc.get());
    selectAnnotation(page, index);
}

// ---------------------------------------------------------------- painting

void AnnotationController::paintOverlay(QPainter& p, int page)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    if (hasSelection() && m_selPage == page) {
        QRectF r = m_view->pageRectToView(page, m_selInfo.rect.translated(m_moveDelta)).adjusted(-3, -3, 3, 3);
        QPen pen(m_view->palette().color(QPalette::Highlight), 1.5, Qt::DashLine);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        p.drawRect(r);
    }
    if (m_boxDragging && m_boxPage == page) {
        const QRectF r = m_view->pageRectToView(page, QRectF(m_boxStart, m_boxEnd).normalized());
        p.setPen(QPen(m_view->palette().color(QPalette::Highlight), 1, Qt::DashLine));
        p.setBrush(QColor(255, 255, 255, 60));
        p.drawRect(r);
    }
    p.restore();
}

void AnnotationController::paintLive(QPainter& p, const QRectF& clip)
{
    if (m_strokePage < 0) return;
    // Only the pieces that are being repainted: a long line takes too long to draw on every move.
    const QTransform t = m_view->pageTransform(m_strokePage);
    const double w = std::max(1.0, m_lineWidth * m_view->logicalScale());
    const QRectF near = clip.adjusted(-w, -w, w, w);
    QPainterPath path;
    if (m_line.size() == 1) {
        path.moveTo(t.map(m_line.first()));
        path.lineTo(t.map(m_line.first() + QPointF(0.1, 0.1)));
    }
    bool open = false;
    for (qsizetype i = 1; i < m_line.size(); ++i) {
        const QPointF a = t.map(m_line[i - 1]), b = t.map(m_line[i]);
        const bool visible = std::max(a.x(), b.x()) >= near.left() && std::min(a.x(), b.x()) <= near.right() &&
                             std::max(a.y(), b.y()) >= near.top() && std::min(a.y(), b.y()) <= near.bottom();
        if (visible && !open) path.moveTo(a);
        if (visible) path.lineTo(b);
        open = visible;
    }
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.strokePath(path, QPen(shownColor(ToolOptions::instance().color(ToolMode::Pen)), w, Qt::SolidLine, Qt::RoundCap,
                            Qt::RoundJoin));
    p.restore();
}

QColor AnnotationController::shownColor(const QColor& c) const
{
    return m_view->darkMode() ? onDarkPage(c) : c;
}

void AnnotationController::paintRecent(QPainter& p, int page, quint64 version) const
{
    for (const Recent& r : m_recent)
        if (r.page == page && r.version > version) paintMark(p, r);
}

void AnnotationController::paintMark(QPainter& p, const Recent& mark) const
{
    const QTransform t = m_view->pageTransform(mark.page);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    if (mark.width > 0) {
        const double w = mark.width * m_view->logicalScale();
        p.strokePath(t.map(mark.path), QPen(shownColor(mark.color), w, Qt::SolidLine, mark.cap, Qt::RoundJoin));
    } else {
        // A dark page is inverted and tinted after the highlight is multiplied with it.
        const bool dark = m_view->darkMode();
        p.setCompositionMode(dark ? QPainter::CompositionMode_Screen : QPainter::CompositionMode_Multiply);
        p.fillPath(t.map(mark.path), dark ? highlightOnDarkPage(mark.color) : mark.color);
    }
    p.restore();
}

void AnnotationController::forgetRecent(int page, quint64 version)
{
    m_recent.removeIf([=](const Recent& r) { return r.page == page && r.version <= version; });
}

void AnnotationController::clearRecent(int page)
{
    if (page < 0) m_recent.clear();
    else m_recent.removeIf([page](const Recent& r) { return r.page == page; });
}
