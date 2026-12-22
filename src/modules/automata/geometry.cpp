#include "geometry.h"
#include "core/i18n.h"
#include "core/js.h"

#include <cmath>
#include <numbers>

namespace flaci::automata {

namespace {

constexpr double Pi = std::numbers::pi;

QPointF fixed2(const QPointF &p) { return {js::fixed2(p.x()), js::fixed2(p.y())}; }
QPointF direction(double a) { return {std::cos(a), std::sin(a)}; }
QPointF position(const State &state) { return {state.x, state.y}; }

/// Searches the points of the curve that are one and one and a half radii away from its ends.
void updateArrowPoints(const State &source, const State &target, TransitionGeometry &geometry)
{
    const QPointF start = position(source);
    const QPointF end = position(target);
    const auto curve = [&](double time) {
        return pointOnBezier(start, end, geometry.control[0], geometry.control[1], time);
    };
    geometry.arrow = {start, end, {}, {}, {}, {}, {}, {}};

    // The search does not converge for every curve, e.g. if two states overlap.
    constexpr int MaxSearchSteps = 1000;
    double time = 250;
    int found = 0;
    for (int step = 0; step < MaxSearchSteps && found < 2; ++step) {
        const QPointF p = curve(0.001 * time);
        const double distance = std::hypot(p.x() - start.x(), p.y() - start.y());
        if (distance == 0)
            break;
        const double wanted = found == 0 ? target.radius : js::round(target.radius * 1.5);
        if (js::round(distance) == wanted) {
            geometry.arrow[4 + found] = p;
            geometry.arrow[found] = curve(1 - 0.001 * time);
            ++found;
        } else {
            time = distance > wanted ? time / 2 : time * 1.5;
        }
    }

    const auto setCorners = [&geometry](int first, double normal, double radius) {
        const QPointF offset = direction(normal) * radius * 0.25;
        geometry.arrow[first + 2] = fixed2(geometry.arrow[first + 1] + offset);
        geometry.arrow[first + 3] = fixed2(geometry.arrow[first + 1] - offset);
    };
    setCorners(0, angle(geometry.arrow[0], geometry.arrow[1]) - Pi / 2, target.radius);
    setCorners(4, angle(geometry.arrow[4], geometry.arrow[5]) + Pi / 2, source.radius);
}

TransitionGeometry loopGeometry(const State &state, const Transition &transition)
{
    TransitionGeometry geometry;
    const QPointF centre = position(state);
    double a = std::atan2((transition.y + state.y) - state.y, (transition.x + state.x) - state.x);
    if (a < 0)
        a += Pi * 2;
    const double spread = a <= Pi ? -Pi / 5 : Pi / 5;
    geometry.control = {fixed2(centre + direction(a + spread) * state.radius * 4.5),
                        fixed2(centre + direction(a - spread) * state.radius * 4.5)};
    geometry.text = fixed2(centre + direction(a) * state.radius * 3.2);

    Qt::Alignment horizontal = Qt::AlignHCenter;
    if (a <= Pi / 2 - Pi / 8 || a >= Pi + Pi / 2 + Pi / 8)
        horizontal = Qt::AlignLeft;
    else if ((a >= Pi / 2 + Pi / 8 && a <= Pi) || (a <= Pi + Pi / 2 - Pi / 8 && a >= Pi))
        horizontal = Qt::AlignRight;
    Qt::Alignment vertical = Qt::AlignVCenter;
    if (a > Pi / 8 && a < Pi - Pi / 8)
        vertical = Qt::AlignTop;
    else if (a > Pi + Pi / 8 && a < Pi * 2 - Pi / 8)
        vertical = Qt::AlignBottom;
    geometry.textAlign = horizontal | vertical;
    return geometry;
}

TransitionGeometry curveGeometry(const State &source, const State &target, const Transition &transition)
{
    TransitionGeometry geometry;
    const QPointF start = position(source);
    const QPointF end = position(target);
    const double bend = transition.x + transition.y;
    const double distance = std::hypot(end.x() - start.x(), end.y() - start.y());
    const double a = angle(start, end);
    const QPointF normal = direction(a - Pi / 2);
    const QPointF along = direction(a) * (distance / 8) * 2;
    geometry.control = {fixed2(normal * bend + start + along), fixed2(normal * bend + end - along)};
    const QPointF top = pointOnBezier(start, end, geometry.control[0], geometry.control[1], 0.5);
    const QPointF text = normal * (Pi / 2) * (bend >= 0 ? 10 : -10) + top;
    geometry.text = fixed2(text);

    const QPointF middle = (start + end) / 2;
    const double da = a < 0 ? a + Pi * 2 : a;
    Qt::Alignment horizontal = Qt::AlignHCenter;
    if (da >= Pi / 8 && da <= Pi / 8 * 7)
        horizontal = Qt::AlignLeft;
    if (da >= Pi + Pi / 8 && da <= Pi + Pi / 8 * 7)
        horizontal = Qt::AlignRight;
    if (text.x() < middle.x() && horizontal == Qt::AlignLeft)
        horizontal = Qt::AlignRight;
    if (text.x() > middle.x() && horizontal == Qt::AlignRight)
        horizontal = Qt::AlignLeft;
    Qt::Alignment vertical = Qt::AlignVCenter;
    if (da <= Pi / 8 * 3 || da >= Pi + Pi / 8 * 5)
        vertical = Qt::AlignBottom;
    if (da >= Pi / 8 * 5 && da <= Pi + Pi / 8 * 3)
        vertical = Qt::AlignTop;
    if (text.y() > middle.y() && vertical == Qt::AlignBottom)
        vertical = Qt::AlignTop;
    if (text.y() < middle.y() && vertical == Qt::AlignTop)
        vertical = Qt::AlignBottom;
    geometry.textAlign = horizontal | vertical;
    return geometry;
}

} // namespace

double angle(const QPointF &from, const QPointF &to) { return std::atan2(to.y() - from.y(), to.x() - from.x()); }

QPointF pointOnBezier(const QPointF &start, const QPointF &end, const QPointF &control1, const QPointF &control2,
                      double t)
{
    const auto mix = [t](const QPointF &p, const QPointF &q) {
        return QPointF((1 - t) * p.x() + t * q.x(), (1 - t) * p.y() + t * q.y());
    };
    const QPointF a = mix(start, control1);
    const QPointF b = mix(control1, control2);
    const QPointF c = mix(control2, end);
    return fixed2(mix(mix(a, b), mix(b, c)));
}

TransitionGeometry transitionGeometry(const State &source, const State &target, const Transition &transition)
{
    TransitionGeometry geometry = source.id == target.id ? loopGeometry(source, transition)
                                                         : curveGeometry(source, target, transition);
    updateArrowPoints(source, target, geometry);
    return geometry;
}

AutomatonGeometry automatonGeometry(const Automaton &automaton)
{
    AutomatonGeometry result;
    for (const State &state : automaton.states) {
        QList<TransitionGeometry> &list = result.emplaceBack();
        for (const Transition &transition : state.transitions) {
            const State *target = automaton.stateById(transition.target);
            if (!target)
                throw Error(T("ERRORS.FILEREADERROR"));
            list.append(transitionGeometry(state, *target, transition));
        }
    }
    return result;
}

} // namespace flaci::automata
