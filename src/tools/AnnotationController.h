#pragma once

#include "mupdf/Document.h"
#include "tools/ToolMode.h"

#include <QObject>
#include <QPainterPath>
#include <QPointer>

#include <memory>

class DocumentView;
class MarkupBar;
class QPainter;
class QTextEdit;

// Creates, selects, moves and deletes annotations for one view. Strokes and
// drags are previewed in Qt and committed to MuPDF once, on release.
class AnnotationController : public QObject {
    Q_OBJECT
public:
    AnnotationController(std::shared_ptr<Document> doc, DocumentView* view);

    // Text markup
    bool addMarkup(ToolMode tool, const QVector<PageQuads>& parts, bool replaceLast = false);   // true if added
    // What addMarkup() would give, while the user is still selecting the text.
    void paintMarkup(QPainter& p, ToolMode tool, int page, const QVector<QuadF>& quads) const;
    bool isMarkup(int page, int index) const;
    void openMarkup(int page, int index, QPointF pt);   // selects it and shows a bar to change or remove it there

    // Sticky notes
    void createNote(int page, QPointF pt);

    // Text boxes: drag a rectangle, then type into an overlay editor
    void beginTextBox(int page, QPointF pt);
    void updateTextBox(QPointF pt);
    void endTextBox();
    void commitTextBox();
    void cancelTextBox();
    bool isEditingTextBox() const { return !m_editor.isNull(); }
    static QString removeText(int type);   // what to call deleting an annotation of this type
    void positionEditor();                 // after the page moved in the view: the editor or the markup bar

    // Pen
    void beginStroke(int page, QPointF pt, double pressure);
    void extendStroke(QPointF pt, double pressure);
    void endStroke();
    void cancelStroke();
    int strokePage() const { return m_strokePage; }

    // Eraser
    void eraseAt(int page, QPointF pt, double tolerance);

    // Selection of existing annotations (Select tool)
    void selectAnnotation(int page, int index);
    void clearSelection();
    bool hasSelection() const { return m_selInfo.index >= 0; }
    int selectedPage() const { return m_selPage; }
    int selectedIndex() const { return m_selInfo.index; }
    int selectedType() const { return m_selInfo.type; }
    bool selectedMovable() const { return m_selInfo.movable; }
    void beginMove(QPointF pt);
    void updateMove(QPointF pt);
    void endMove();

    void paintOverlay(QPainter& p, int page);   // per page, after the page image
    // Pen strokes and markup that an image of this page version doesn't have yet, so that they
    // stay on screen while the page is rendered again. forgetRecent() drops them once it is there.
    void paintRecent(QPainter& p, int page, quint64 version) const;
    void forgetRecent(int page, quint64 version);
    void clearRecent(int page = -1);
    void paintLive(QPainter& p, const QRectF& clip);   // in-progress pen stroke

public slots:
    void editSelectedNote();
    void deleteSelected();
    void changeSelectedColor();
    void changeSelectedLineWidth();
    void changeSelectedFontSize();

signals:
    void changed();
    void textBoxEditingChanged();   // an overlay editor opened or closed

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    struct Recent {
        int page;
        quint64 version;            // the first one that has it
        QPainterPath path;          // page space
        QColor color;
        double width;               // 0: filled, as a highlight
        Qt::PenCapStyle cap = Qt::RoundCap;
    };

    void positionMarkupBar();
    bool editTextDialog(const QString& title, QString* text, bool* deleteRequested);
    double strokeWidth() const;
    void updateLine();
    QRect viewBounds(const QRectF& points, double width) const;
    QColor shownColor(const QColor& c) const;
    Recent markupLook(ToolMode tool, int page, const QuadF& quad) const;
    void paintMark(QPainter& p, const Recent& mark) const;

    std::shared_ptr<Document> m_doc;
    DocumentView* m_view;

    // pen
    int m_strokePage = -1;
    QVector<QPointF> m_stroke;      // the input
    QVector<QPointF> m_line;        // what it looks like, see smoothStroke()
    double m_lineWidth = 0;
    double m_pressureSum = 0;
    QVector<Recent> m_recent;

    // text box
    int m_boxPage = -1;
    QPointF m_boxStart, m_boxEnd;
    bool m_boxDragging = false;
    QRectF m_boxRect;
    QPointer<QTextEdit> m_editor;

    // selected annotation
    int m_selPage = -1;
    AnnotInfo m_selInfo;
    bool m_moving = false;
    QPointF m_moveStart, m_moveDelta;
    MarkupBar* m_markupBar = nullptr;   // made when first needed
    QPointF m_markupPos;                // where it was clicked, on m_selPage
    bool m_positioningBar = false;
};
