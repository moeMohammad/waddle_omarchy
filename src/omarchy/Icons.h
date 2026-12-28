#pragma once

#include <QIcon>

// Line icons in the style of Omarchy's own apps, drawn in the theme's colors whenever they are
// painted, so a theme switch needs no new icons.
QIcon omarchyIcon(const char* name);

// Draws the icon into `rect` in one color.
void drawOmarchyIcon(QPainter* p, const char* name, const QRectF& rect, const QColor& color);
