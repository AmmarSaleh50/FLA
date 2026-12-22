// Lines and backgrounds of diagrams in the style of the theme, e.g. drawn by hand on a board.
#pragma once
#include <QColor>
#include <QPen>
#include <QPolygonF>

class QPainter;
class QPainterPath;

namespace flaci::gui {

/// Points along `path`. They waver a little if the theme is drawn by hand; the same seed gives the same line.
QPolygonF handDrawn(const QPainterPath &path, uint seed, double wobble = 1.6);
QPen chalkPen(const QColor &color, double width); ///< grainy on the chalkboard
/// The pattern of the theme along a grid. `step` is in the coordinates of the painter.
void paintGrid(QPainter &painter, const QRectF &area, double step);
/// Draws the first part of a line, up to `progress` (0 to 1) of its points.
void drawHandDrawn(QPainter &painter, const QPolygonF &line, double progress = 1);
bool animationsEnabled(); ///< false if the user has switched them off in the system

} // namespace flaci::gui
