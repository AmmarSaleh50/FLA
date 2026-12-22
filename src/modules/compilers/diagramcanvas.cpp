#include "diagramcanvas.h"
#include "core/js.h"
#include "diagrampainter.h"

#include <QMouseEvent>
#include <QPainter>

namespace flaci::gui {

using tdiag::Element;

namespace {

constexpr int HighlightDuration = 500;
constexpr int Margin = 20;

/// Elements in drawing order, the topmost last.
QList<const Element *> stacked(const tdiag::Diagram &diagram)
{
    QList<const Element *> result;
    for (const Element &element : diagram.elements())
        result.append(&element);
    std::stable_sort(result.begin(), result.end(),
                     [](const Element *a, const Element *b) { return a->zIndex < b->zIndex; });
    return result;
}

} // namespace

DiagramCanvas::DiagramCanvas(tdiag::Diagram &diagram, QWidget *parent) : QWidget(parent), m_diagram(diagram)
{
    setMouseTracking(true);
    m_animation.setInterval(30);
    connect(&m_animation, &QTimer::timeout, this, [this] {
        m_highlights.removeIf([](const auto &entry) { return entry.value().hasExpired(HighlightDuration); });
        if (m_highlights.isEmpty())
            m_animation.stop();
        update();
    });
}

double DiagramCanvas::snapped(double value) { return js::round(value / 10) * 10; }

void DiagramCanvas::refresh()
{
    QRectF extent(QPointF(0, 0), QSizeF(m_viewport));
    for (const Element &element : m_diagram.elements())
        extent |= elementRect(element).translated(element.x, element.y).adjusted(0, 0, Margin, Margin);
    // the area does not shrink below the mouse during a drag operation
    QSize size = extent.size().toSize();
    if (m_pressed)
        size = size.expandedTo(this->size());
    resize(size);
    update();
}

void DiagramCanvas::setViewportSize(const QSize &size)
{
    m_viewport = size;
    refresh();
}

void DiagramCanvas::highlight(const QList<int> &elements)
{
    for (int id : elements)
        m_highlights[id].start();
    m_animation.start();
    update();
}

int DiagramCanvas::elementAt(const QPointF &position) const
{
    const QList<const Element *> elements = stacked(m_diagram);
    for (auto it = elements.crbegin(); it != elements.crend(); ++it)
        if (elementContains(**it, position - QPointF((*it)->x, (*it)->y)))
            return (*it)->id;
    return 0;
}

void DiagramCanvas::paintEvent(QPaintEvent *event)
{
    QPainter painter(this);
    painter.fillRect(event->rect(), QColor(250, 250, 250));
    for (const Element *element : stacked(m_diagram)) {
        ElementStyle style;
        style.selected = m_diagram.isSelected(element->id);
        style.dashed = !element->isCodeDefined();
        style.docks = true;
        if (const auto it = m_highlights.constFind(element->id); it != m_highlights.cend())
            style.highlight = std::max(0.0, 1.0 - double(it->elapsed()) / HighlightDuration);
        painter.save();
        painter.translate(element->x, element->y);
        drawElement(painter, *element, style);
        painter.restore();
    }
}

void DiagramCanvas::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton)
        return;
    m_pressed = elementAt(event->position());
    m_dragged = false;
    if (!m_pressed) {
        m_diagram.clearSelection();
    } else {
        m_selectedByPress = !m_diagram.isSelected(m_pressed);
        if (m_selectedByPress)
            m_diagram.select(m_pressed);
        m_pressPosition = event->position();
        m_startPositions.clear();
        for (int id : m_diagram.selection())
            m_startPositions.insert(id, QPointF(m_diagram.find(id)->x, m_diagram.find(id)->y));
    }
    emit selectionChanged();
    refresh();
}

void DiagramCanvas::mouseMoveEvent(QMouseEvent *event)
{
    if (!m_pressed) {
        setCursor(elementAt(event->position()) ? Qt::OpenHandCursor : Qt::ArrowCursor);
        return;
    }
    if (!m_startPositions.contains(m_pressed))
        return;
    const QPointF start = m_startPositions.value(m_pressed);
    const QPointF moved = start + event->position() - m_pressPosition;
    QPointF offset = QPointF(snapped(moved.x()), snapped(moved.y())) - start;
    // a group keeps its arrangement at the edges
    for (const QPointF &position : std::as_const(m_startPositions)) {
        offset.setX(std::max(offset.x(), -position.x()));
        offset.setY(std::max(offset.y(), -position.y()));
    }
    // a click with a tiny movement must not shift elements to the raster
    if (!m_dragged && (event->position() - m_pressPosition).manhattanLength() < 5)
        return;
    m_dragged = true;
    setCursor(Qt::ClosedHandCursor);
    for (auto it = m_startPositions.cbegin(); it != m_startPositions.cend(); ++it) {
        if (Element *element = m_diagram.find(it.key())) {
            element->x = it->x() + offset.x();
            element->y = it->y() + offset.y();
        }
    }
    m_diagram.refresh();
    refresh();
}

void DiagramCanvas::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || !m_pressed)
        return;
    const int id = m_pressed;
    m_pressed = 0;
    if (!m_dragged && !m_selectedByPress)
        m_diagram.select(id);
    setCursor(Qt::OpenHandCursor);
    m_diagram.refresh();
    refresh();
    emit selectionChanged();
    if (m_dragged)
        emit elementsMoved();
}

} // namespace flaci::gui
