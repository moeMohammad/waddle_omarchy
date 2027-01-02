#pragma once

#include <QColor>
#include <QFrame>
#include <QList>

class QHBoxLayout;
class QSpacerItem;
class QToolButton;

// The small floating bar next to a highlight, underline or strike-out that was clicked:
// preset colors and a button to remove it.
class MarkupBar : public QFrame {
    Q_OBJECT
public:
    explicit MarkupBar(QWidget* parent);

    void setMarkup(const QString& removeText, const QColor& color);
    void fitWidth(int maxWidth);   // collapses the remove label to icon-only if needed to stay inside maxWidth

signals:
    void colorChosen(const QColor& color);
    void removeClicked();

protected:
    bool event(QEvent* e) override;
    void changeEvent(QEvent* e) override;

private:
    void scaleUi();

    QHBoxLayout* m_row = nullptr;
    QSpacerItem* m_gap = nullptr;
    QToolButton* m_remove = nullptr;
    QList<QToolButton*> m_colors;
};
