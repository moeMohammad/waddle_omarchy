#pragma once

#include <QProxyStyle>

struct ThemeLook;

// Fusion with Omarchy's marks: what a style sheet can't draw without image files.
class OmarchyStyle : public QProxyStyle {
    Q_OBJECT
public:
    OmarchyStyle();
    void polish(QWidget* widget) override;
    void drawPrimitive(PrimitiveElement element, const QStyleOption* option, QPainter* painter,
                       const QWidget* widget) const override;
    int pixelMetric(PixelMetric metric, const QStyleOption* option, const QWidget* widget) const override;
    int styleHint(StyleHint hint, const QStyleOption* option, const QWidget* widget,
                  QStyleHintReturn* returnData) const override;
    QIcon standardIcon(StandardPixmap pixmap, const QStyleOption* option, const QWidget* widget) const override;
    QPixmap standardPixmap(StandardPixmap pixmap, const QStyleOption* option, const QWidget* widget) const override;
};

// `images` is a folder for the arrows of combo and spin boxes, which style sheets only take as files.
QString omarchyStyleSheet(const ThemeLook& look, const QString& images);
