#include "canvas.h"
#include "core/i18n.h"
#include "core/js.h"
#include "gui/chalk.h"
#include "gui/theme.h"

#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPainterPath>
#include <cmath>

namespace flaci::automata {

namespace {

constexpr double Grid = 10;
constexpr QSizeF MinimumExtent(1920, 1080);
constexpr double NewStateDistance = 4; ///< radii between source and pointer before a new state is offered
constexpr double Margin = 100;
constexpr double ClickTolerance = 3; ///< pixels the pointer may move during a click
constexpr int BarWidth = 16;
constexpr int BarStep = 20;

QPointF snap(const QPointF &p) { return {js::round(p.x() / Grid) * Grid, js::round(p.y() / Grid) * Grid}; }
double distance(const QPointF &a, const QPointF &b) { return std::hypot(a.x() - b.x(), a.y() - b.y()); }

} // namespace

Canvas::Canvas(AutomatonDocument *document, QWidget *parent) : QWidget(parent), m_document(document)
{
    setObjectName(QStringLiteral("automatonCanvas"));
    setMouseTracking(true);
    connect(document, &AutomatonDocument::changed, this, [this](AutomatonDocument::Change change) {
        if (change == AutomatonDocument::Change::Replaced) {
            m_highlight = {};
            m_drag = Drag::None;
            cancelNewTransition();
        }
        if (m_drag == Drag::None)
            updateExtent();
        update();
    });
    updateExtent();
}

void Canvas::setZoom(int percent)
{
    m_zoom = percent;
    updateExtent();
    update();
}

void Canvas::updateExtent()
{
    const QRectF bounds =
        contentBounds(m_document->automaton(), m_document->geometry()).adjusted(-Margin, -Margin, Margin, Margin);
    // content with negative coordinates moves the origin, otherwise it stays in place
    m_origin = {bounds.left() < -Margin ? bounds.left() : 0, bounds.top() < -Margin ? bounds.top() : 0};
    const QRectF extent(m_origin, QPointF(std::max(MinimumExtent.width(), bounds.right()),
                                          std::max(MinimumExtent.height(), bounds.bottom())));
    QSize size = (extent.size() * m_zoom / 100).toSize();
    if (parentWidget())
        size = size.expandedTo(parentWidget()->size());
    resize(size);
}

QPointF Canvas::toDocument(const QPointF &position) const { return position * 100 / m_zoom + m_origin; }
QPoint Canvas::toWidget(const QPointF &point) const { return ((point - m_origin) * m_zoom / 100).toPoint(); }

void Canvas::select(int state, const TransitionRef &transition)
{
    m_highlight.selectedState = state;
    m_highlight.selectedTransition = transition;
    update();
}

void Canvas::setPlaying(int state, const TransitionRef &transition, int label)
{
    m_highlight.playingState = state;
    m_highlight.playingTransition = transition;
    m_highlight.playingLabel = label;
    update();
}

void Canvas::setTransitionMode(bool on)
{
    if (!on)
        cancelNewTransition();
    if (m_transitionMode == on)
        return;
    m_transitionMode = on;
    if (on)
        emit hint(T("AUTOEDIT.CLICKSOURCESTATE"));
    emit transitionModeChanged(on);
}

Canvas::Hit Canvas::hitTest(const QPointF &point) const
{
    const Automaton &a = m_document->automaton();
    const AutomatonGeometry &geometry = m_document->geometry();
    // topmost elements first: labels, states, transitions
    for (qsizetype s = a.states.size() - 1; s >= 0; --s)
        for (int t = int(a.states[s].transitions.size()) - 1; t >= 0; --t)
            if (labelRect(a.states[s].transitions[t], geometry[s][t]).contains(point))
                return {0, false, {a.states[s].id, t}, true};
    for (qsizetype s = a.states.size() - 1; s >= 0; --s) {
        const State &state = a.states[s];
        const double d = distance(point, {state.x, state.y});
        if (d <= state.radius + RingOffset + RingWidth / 2)
            return {state.id, d >= state.radius + RingOffset - RingWidth / 2, {}, false};
    }
    QPainterPathStroker stroker;
    stroker.setWidth(HaloWidth);
    for (qsizetype s = a.states.size() - 1; s >= 0; --s) {
        const State &state = a.states[s];
        for (int t = int(state.transitions.size()) - 1; t >= 0; --t) {
            const State *target = a.stateById(state.transitions[t].target);
            const QPainterPath path = transitionPath(state, *target, geometry[s][t]);
            const QRectF area = path.boundingRect().adjusted(-HaloWidth, -HaloWidth, HaloWidth, HaloWidth);
            if (area.contains(point) && stroker.createStroke(path).contains(point))
                return {0, false, {state.id, t}, false};
        }
    }
    return {};
}

void Canvas::hover(const Hit &hit)
{
    m_highlight.hoveredState = hit.ring ? 0 : hit.state;
    m_highlight.hoveredRing = hit.ring && !m_transitionMode ? hit.state : 0;
    m_highlight.hoveredTransition = hit.transition;
    m_highlight.hoveredLabel = hit.label;
    if (hit.ring && !m_transitionMode)
        setCursor(Qt::DragLinkCursor);
    else if (hit.state || hit.label)
        setCursor(Qt::PointingHandCursor);
    else if (hit.transition.isValid())
        setCursor(Qt::SizeAllCursor);
    else
        unsetCursor();
    update();
}

void Canvas::leaveEvent(QEvent *)
{
    if (m_drag == Drag::None)
        hover({});
}

void Canvas::startNewTransition(int source, const QPointF &point)
{
    m_newSource = source;
    m_newTarget = 0;
    m_createsState = false;
    const State *state = m_document->automaton().stateById(source);
    m_newEnd = m_transitionMode ? QPointF(state->x, state->y) : point;
}

void Canvas::moveNewTransition(const QPointF &point)
{
    const State *source = m_document->automaton().stateById(m_newSource);
    m_newTarget = hitTest(point).state;
    m_newEnd = point;
    m_createsState = m_newTarget == 0 && distance({source->x, source->y}, point) > source->radius * NewStateDistance;
    if (m_createsState)
        m_newEnd = snap(point);
    m_highlight.selectedState = m_newTarget;
    update();
}

void Canvas::finishNewTransition()
{
    const int source = m_newSource;
    const int target = m_newTarget;
    const bool createState = m_createsState;
    const QPointF end = m_newEnd;
    cancelNewTransition();
    if (createState)
        m_document->addStateWithTransition(source, end);
    else if (target)
        m_document->addTransition(source, target);
}

void Canvas::cancelNewTransition()
{
    if (!m_newSource)
        return;
    m_newSource = m_newTarget = 0;
    m_createsState = false;
    m_highlight.selectedState = 0;
    update();
}

void Canvas::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || m_drag != Drag::None)
        return;
    const QPointF point = toDocument(event->position());
    const Hit hit = hitTest(point);
    m_moved = false;
    m_dragStart = point;

    if (m_transitionMode) {
        if (m_newSource) {
            moveNewTransition(point);
            if (hit.state || m_createsState)
                finishNewTransition();
            setTransitionMode(false);
        } else if (hit.state) {
            startNewTransition(hit.state, point);
            m_highlight.selectedState = hit.state;
            emit hint(T("AUTOEDIT.CLICKTARGETSTATE"));
        } else {
            setTransitionMode(false);
        }
        if (!hit.state)
            emit backgroundPressed();
        update();
        return;
    }
    if (hit.state && hit.ring) {
        emit backgroundPressed(); // closes the popups
        m_drag = Drag::NewTransition;
        startNewTransition(hit.state, point);
    } else if (hit.state) {
        const State *state = m_document->automaton().stateById(hit.state);
        m_drag = Drag::State;
        m_dragState = hit.state;
        m_dragItemStart = {state->x, state->y};
    } else if (hit.transition.isValid()) {
        const Transition *transition = findTransition(m_document->automaton(), hit.transition);
        m_drag = Drag::Transition;
        m_dragTransition = hit.transition;
        m_dragItemStart = {transition->x, transition->y};
    } else {
        clearSelection();
        emit backgroundPressed();
    }
}

/// Transitions between two states move along their normal, loops turn around their state.
void Canvas::bend(const QPointF &point)
{
    const Automaton &a = m_document->automaton();
    const Transition *transition = findTransition(a, m_dragTransition);
    if (!transition)
        return;
    QPointF offset(js::round(point.x() - m_dragStart.x()), js::round(point.y() - m_dragStart.y()));
    if (transition->target != m_dragTransition.state) {
        const State *source = a.stateById(m_dragTransition.state);
        const State *target = a.stateById(transition->target);
        const double normal = angle({source->x, source->y}, {target->x, target->y}) - std::acos(0.0);
        offset = {std::cos(normal) * offset.x() * 1.4, std::sin(normal) * offset.y() * 1.4};
    }
    const QPointF position = snap(m_dragItemStart + offset);
    if (position == QPointF(transition->x, transition->y))
        return;
    m_moved = true;
    m_document->bendTransition(m_dragTransition, position);
}

void Canvas::mouseMoveEvent(QMouseEvent *event)
{
    const QPointF point = toDocument(event->position());
    switch (m_drag) {
    case Drag::None:
        if (m_newSource)
            moveNewTransition(point);
        else
            hover(hitTest(point));
        return;
    case Drag::NewTransition:
        if (!m_moved && distance(point, m_dragStart) * m_zoom / 100 < ClickTolerance)
            return;
        m_moved = true;
        moveNewTransition(point);
        return;
    case Drag::State: {
        const State *state = m_document->automaton().stateById(m_dragState);
        const QPointF position = snap(m_dragItemStart
                                      + QPointF(js::round(point.x() - m_dragStart.x()),
                                                js::round(point.y() - m_dragStart.y())));
        if (state && position != QPointF(state->x, state->y)
            && distance(point, m_dragStart) * m_zoom / 100 >= ClickTolerance) {
            m_moved = true;
            m_document->moveState(m_dragState, position);
        }
        return;
    }
    case Drag::Transition:
        bend(point);
        return;
    }
}

void Canvas::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || m_drag == Drag::None)
        return;
    const Drag drag = m_drag;
    m_drag = Drag::None;
    const QPoint position = event->globalPosition().toPoint();
    if (drag == Drag::NewTransition) {
        if (m_moved) {
            finishNewTransition();
        } else { // a click on the ring: the next click selects the target
            m_transitionMode = true;
            emit transitionModeChanged(true);
        }
    } else if (m_moved) {
        m_document->finishMove();
    } else if (drag == Drag::State) {
        emit stateClicked(m_dragState, position);
    } else {
        emit transitionClicked(m_dragTransition, position);
    }
    if (!m_newSource)
        hover(hitTest(toDocument(event->position())));
}

void Canvas::paintEvent(QPaintEvent *event)
{
    QPainter painter(this);
    painter.fillRect(rect(), gui::color::Background());
    painter.scale(m_zoom / 100.0, m_zoom / 100.0);
    painter.translate(-m_origin);
    gui::paintGrid(painter, QRectF(toDocument(event->rect().topLeft()), toDocument(event->rect().bottomRight())),
              2 * Grid);
    paintAutomaton(painter, m_document->automaton(), m_document->type(), m_document->geometry(), m_highlight,
                   &m_document->check());
    if (!m_newSource)
        return;
    const State *source = m_document->automaton().stateById(m_newSource);
    if (m_createsState) {
        painter.setOpacity(0.5);
        painter.setPen(QPen(gui::color::Stroke(), 2));
        painter.setBrush(gui::color::SurfaceRaised());
        painter.drawEllipse(m_newEnd, source->radius, source->radius);
        painter.setOpacity(1);
    }
    paintNewTransition(painter, {source->x, source->y}, m_newEnd);
}

CanvasView::CanvasView(AutomatonDocument *document, QWidget *parent) : QScrollArea(parent)
{
    setFrameShape(QFrame::NoFrame);
    viewport()->setAutoFillBackground(false);
    m_canvas = new Canvas(document, viewport());
    setWidget(m_canvas);
}

void CanvasView::resizeEvent(QResizeEvent *event)
{
    QScrollArea::resizeEvent(event);
    m_canvas->updateExtent();
}

ZoomBar::ZoomBar(QWidget *parent) : QWidget(parent)
{
    setFixedSize(6 * BarStep, 24);
    setCursor(Qt::PointingHandCursor);
}

void ZoomBar::setZoom(int percent)
{
    m_zoom = percent;
    update();
}

void ZoomBar::paintEvent(QPaintEvent *)
{
    static const gui::ThemeColor CurrentZoom = gui::color::Accent;
    static const gui::ThemeColor OtherZoom = gui::color::BorderStrong;
    QPainter painter(this);
    for (int i = 0; i < 6; ++i) {
        const int percent = (i + 1) * 25;
        const int barHeight = BarWidth * percent / 100;
        painter.setPen(Qt::NoPen);
        painter.setBrush(percent == m_zoom ? CurrentZoom() : OtherZoom());
        painter.drawRoundedRect(i * BarStep, height() - barHeight, BarWidth, barHeight, 2, 2);
    }
}

void ZoomBar::mousePressEvent(QMouseEvent *event)
{
    const int index = int(event->position().x()) / BarStep;
    if (index >= 0 && index < 6)
        emit selected((index + 1) * 25);
}

} // namespace flaci::automata
