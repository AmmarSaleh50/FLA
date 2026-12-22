// Drawing of T-diagram elements, shared by canvas, component palette and thumbnails.
#pragma once
#include "diagram.h"

#include <QFont>
#include <QRectF>

class QPainter;

namespace flaci::gui {

struct ElementStyle {
    bool selected = false;
    bool dashed = false;    ///< element without content
    bool docks = false;     ///< show the connections
    double highlight = 0;   ///< 1 = fully highlighted while the diagram is running
};

QFont diagramFont();
/// Bounding rectangle relative to the position of the element.
QRectF elementRect(const tdiag::Element &element);
/// True if the point (relative to the position) hits one of the blocks.
bool elementContains(const tdiag::Element &element, const QPointF &point);
/// Draws the element at the origin.
void drawElement(QPainter &painter, const tdiag::Element &element, const ElementStyle &style = {});

} // namespace flaci::gui
