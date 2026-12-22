// Port of autoLayoutAutomaton.js: randomised grid placement scored by a penalty function.
#include "ea.h"

#include <cmath>
#include <limits>
#include <numbers>
#include <optional>
#include <ranges>

namespace flaci {

namespace {

constexpr double Forbidden = 999999;
constexpr double Pi = std::numbers::pi;
bool g_layoutSuspended = false;

double lineDistance(double x1, double y1, double x2, double y2, double px, double py)
{
    if (px < x1 && px < x2) return Forbidden;
    if (px > x1 && px > x2) return Forbidden;
    if (py < y1 && py < y2) return Forbidden;
    if (py > y1 && py > y2) return Forbidden;
    const double length = (x1 - x2) * (x1 - x2) + (y1 - y2) * (y1 - y2);
    double x = x1;
    double y = y2;
    if (length != 0) {
        const double u = ((px - x1) * (x2 - x1) + (py - y1) * (y2 - y1)) / length;
        x = x1 + u * (x2 - x1);
        y = y1 + u * (y2 - y1);
    }
    return std::sqrt((x - px) * (x - px) + (y - py) * (y - py));
}

bool within(double value, double a, double b)
{
    return a >= b ? (b <= value && value <= a) : (a <= value && value <= b);
}

bool linesIntersect(double x1, double y1, double x2, double y2, double x3, double y3, double x4, double y4)
{
    const double divisor = (x1 - x2) * (y3 - y4) - (y1 - y2) * (x3 - x4);
    const double x = ((x1 * y2 - y1 * x2) * (x3 - x4) - (x1 - x2) * (x3 * y4 - y3 * x4)) / divisor;
    const double y = ((x1 * y2 - y1 * x2) * (y3 - y4) - (y1 - y2) * (x3 * y4 - y3 * x4)) / divisor;
    if (std::isnan(x) || std::isnan(y))
        return false;
    if (!within(x, x1, x2) || !within(y, y1, y2) || !within(x, x3, x4) || !within(y, y3, y4))
        return false;
    if (x1 == x3 && y1 == y3) return false;
    if (x1 == x4 && y1 == y4) return false;
    if (x2 == x3 && y2 == y3) return false;
    if (x2 == x4 && y2 == y4) return false;
    return true;
}

const Transition *transitionTo(const State &from, const State &to)
{
    for (const Transition &transition : from.transitions)
        if (transition.target == to.id)
            return &transition;
    return nullptr;
}

Transition *transitionTo(State &from, const State &to)
{
    for (Transition &transition : from.transitions) // non-const iteration detaches shared data
        if (transition.target == to.id)
            return &transition;
    return nullptr;
}

double distance(double x1, double y1, double x2, double y2)
{
    return std::sqrt((x2 - x1) * (x2 - x1) + (y2 - y1) * (y2 - y1));
}

double intersectionPenalty(const Automaton &a, const Transition &t)
{
    const State *s1 = a.stateById(t.source);
    const State *s2 = a.stateById(t.target);
    if (!s1 || !s2)
        return 0;

    // Loops must never be crossed by other transitions.
    const bool nearX = std::abs(s2->x - s1->x) <= 220;
    const bool nearY = std::abs(s2->y - s1->y) <= 220;
    if (const Transition *loop = transitionTo(*s1, *s1)) {
        if (loop->y == -40 && s1->y > s2->y && nearX) return Forbidden;
        if (loop->y == 40 && s1->y < s2->y && nearX) return Forbidden;
        if (loop->x == 40 && s1->x < s2->x && nearY) return Forbidden;
        if (loop->x == -40 && s1->x > s2->x && nearY) return Forbidden;
    }
    if (const Transition *loop = transitionTo(*s2, *s2)) {
        if (loop->y == -40 && s1->y < s2->y && nearX) return Forbidden;
        if (loop->y == 40 && s1->y > s2->y && nearX) return Forbidden;
        if (loop->x == 40 && s1->x > s2->x && nearY) return Forbidden;
        if (loop->x == -40 && s1->x < s2->x && nearY) return Forbidden;
    }

    // The middle of a bent transition should keep its distance from other states.
    if (s1 != s2 && t.x != 0) {
        const double offset = t.y + t.x;
        const double length = distance(s1->x, s1->y, s2->x, s2->y);
        const double angle = std::atan2(s2->y - s1->y, s2->x - s1->x);
        const double nx = std::cos(angle - Pi / 2) * offset;
        const double ny = std::sin(angle - Pi / 2) * offset;
        const double tx = std::cos(angle) * length / 4;
        const double ty = std::sin(angle) * length / 4;
        const double c1x = js::fixed2(nx + s1->x + tx), c1y = js::fixed2(ny + s1->y + ty);
        const double c2x = js::fixed2(nx + s2->x - tx), c2y = js::fixed2(ny + s2->y - ty);
        // point on the cubic Bézier curve at t = 0.5
        const double px = js::fixed2((s1->x + 3 * c1x + 3 * c2x + s2->x) / 8);
        const double py = js::fixed2((s1->y + 3 * c1y + 3 * c2y + s2->y) / 8);
        for (const State &state : a.states) {
            if (&state == s1 || &state == s2)
                continue;
            const double d = distance(state.x, state.y, px, py);
            if (d < 200)
                return 3333 + (2000 - d * 10);
        }
    }

    // Transitions must not run through other states.
    for (const State &state : a.states) {
        if (&state == s1 || &state == s2)
            continue;
        const double d = lineDistance(s1->x, s1->y, s2->x, s2->y, state.x, state.y);
        if (d == 0) return Forbidden;
        if (d < 50) return 1000;
    }

    // Transitions should not cross each other.
    for (const State &state : a.states) {
        if (&state == s1 || &state == s2)
            continue;
        for (const Transition &other : state.transitions) {
            const State *target = a.stateById(other.target);
            if (target && linesIntersect(s1->x, s1->y, s2->x, s2->y, state.x, state.y, target->x, target->y))
                return 3333;
        }
    }
    return 0;
}

double layoutValue(const Automaton &a)
{
    double sum = 0;
    for (const State &state : a.states) {
        if (state.start) {
            const Transition *loop = transitionTo(state, state);
            if (loop && loop->x == -40)
                sum += Forbidden; // keep the start arrow free
        }
        for (const Transition &transition : state.transitions) {
            if (transition.target != state.id) {
                const State *target = a.stateById(transition.target);
                sum += target ? distance(state.x, state.y, target->x, target->y) : Forbidden;
            }
            sum += intersectionPenalty(a, transition);
        }
    }
    return sum;
}

struct Attempt {
    Automaton automaton;
    double value = 0;
};

void shuffle(QList<State> &states)
{
    for (int i = int(states.size()); i > 0;) {
        const int j = js::randomInt(i);
        --i;
        states.swapItemsAt(i, j);
    }
}

/// Tries the four directions for a loop in random order and keeps the cheapest.
void orientLoop(Automaton &a, Transition &loop)
{
    QList<QPointF> directions{{0, -40}, {0, -40}, {40, 0}, {-40, 0}};
    QPointF best = directions.takeAt(js::randomInt(4));
    loop.x = best.y();
    loop.y = best.x();
    double before = layoutValue(a);
    while (!directions.isEmpty()) {
        const QPointF candidate = directions.takeAt(js::randomInt(int(directions.size())));
        loop.x = candidate.y();
        loop.y = candidate.x();
        const double after = layoutValue(a);
        if (before > after) {
            before = after;
            best = candidate;
        }
    }
    loop.x = best.y();
    loop.y = best.x();
}

QPointF gridPoint(int column, int row) { return {150.0 + 220 * column, 150.0 + 220 * row}; }

std::optional<Attempt> layoutAttempt(const Automaton &source, bool rename, QStringList &used)
{
    Automaton a = source;
    shuffle(a.states);
    for (int i = 1; i < a.states.size(); ++i) {
        if (a.states[i].start) {
            a.states.swapItemsAt(0, i);
            break;
        }
    }
    a.states[0].x = 150;
    a.states[0].y = 150;

    QList<QPointF> places;
    const int grid = int(std::ceil(std::sqrt(double(a.states.size()))));
    for (int column = 0; column < grid + 1; ++column)
        for (int row = 0; row < grid; ++row)
            if (column != 0 || row != 0)
                places.append(gridPoint(column, row));

    QString combination;
    for (const auto [i, state] : std::views::enumerate(a.states)) {
        if (rename)
            state.name = QStringLiteral("q%1").arg(i);
        if (i > 0) {
            const QPointF place = places.takeAt(js::randomInt(int(places.size())));
            state.x = place.x();
            state.y = place.y();
        }
        for (Transition &transition : state.transitions)
            transition.x = transition.y = 0;
        combination += QStringLiteral("%1|%2|%3,").arg(state.id).arg(state.x).arg(state.y);
    }
    if (used.contains(combination))
        return std::nullopt;
    used.append(combination);

    for (State &state : a.states)
        for (Transition &transition : state.transitions)
            if (transition.source == transition.target)
                orientLoop(a, transition);

    const double value = layoutValue(a);
    return Attempt{a, value};
}

Attempt singleStateAttempt(const Automaton &source, int id)
{
    Automaton a = source;
    shuffle(a.states);
    State *state = a.stateById(id);
    if (!state)
        throw Error(QStringLiteral("autoLayout: unknown state"));

    QList<QPointF> places;
    const int grid = int(std::ceil(std::sqrt(double(a.states.size()))));
    for (int column = 0; column < grid + 1; ++column) {
        for (int row = 0; row < grid; ++row) {
            if (column == 0 && row == 0)
                continue;
            const QPointF place = gridPoint(column, row);
            const bool occupied = std::any_of(a.states.cbegin(), a.states.cend(), [&](const State &s) {
                return s.x == place.x() && s.y == place.y();
            });
            if (!occupied)
                places.append(place);
        }
    }
    if (!places.isEmpty()) {
        const QPointF place = places.at(js::randomInt(int(places.size())));
        state->x = place.x();
        state->y = place.y();
    }
    for (State &s : a.states)
        for (Transition &transition : s.transitions)
            if (transition.source == id || transition.target == id)
                transition.x = transition.y = 0;
    for (State &s : a.states)
        for (Transition &transition : s.transitions)
            if (transition.source == id && transition.target == id)
                orientLoop(a, transition);
    const double value = layoutValue(a);
    return Attempt{a, value};
}

void bendSingle(Automaton &a, Transition &transition, double amount)
{
    const double straight = layoutValue(a);
    transition.x = 55 * amount;
    transition.y = 0;
    const double positive = layoutValue(a);
    transition.x = -55 * amount;
    const double negative = layoutValue(a);
    if (negative > positive)
        transition.x = 55 * amount;
    if (negative >= straight && positive >= straight)
        transition.x = 0;
}

void arrangeTransitions(Automaton &a, State &s1, State &s2, int amount)
{
    if (s1.id == s2.id)
        return;
    Transition *forward = transitionTo(s1, s2);
    Transition *backward = transitionTo(s2, s1);
    if (forward && backward) {
        const double bend = amount == 0 ? 50 : 55 * amount;
        forward->x = backward->x = bend;
        forward->y = backward->y = 0;
        return;
    }
    if (s1.x == s2.x || s1.y == s2.y)
        return;
    if (forward)
        bendSingle(a, *forward, amount);
    else if (backward)
        bendSingle(a, *backward, amount);
}

} // namespace

LayoutSuspender::LayoutSuspender() : m_previous(g_layoutSuspended) { g_layoutSuspended = true; }
LayoutSuspender::~LayoutSuspender() { g_layoutSuspended = m_previous; }
bool LayoutSuspender::active() { return g_layoutSuspended; }

Automaton autoLayout(const Automaton &automaton, const LayoutOptions &options)
{
    if (g_layoutSuspended || automaton.states.isEmpty())
        return automaton;

    Automaton a = automaton;
    std::optional<Attempt> best;
    const auto consider = [&best](const Attempt &attempt) {
        if (!best || attempt.value < best->value)
            best = attempt;
    };
    if (options.onlyState != 0 && !options.transitionsOnly) {
        for (int i = 0; i < 100; ++i)
            consider(singleStateAttempt(automaton, options.onlyState));
    } else if (!options.transitionsOnly) {
        QStringList used;
        const int attempts = int(std::ceil(1000.0 / automaton.states.size()));
        for (int i = 0; i < attempts; ++i)
            if (const auto attempt = layoutAttempt(automaton, options.rename, used))
                consider(*attempt);
    }
    if (best)
        a = best->automaton;

    for (State &s1 : a.states) {
        for (State &s2 : a.states) {
            if (options.onlyState != 0 && s2.id != options.onlyState && s1.id != options.onlyState)
                continue;
            const double d = distance(s1.x, s1.y, s2.x, s2.y);
            arrangeTransitions(a, s1, s2, int(std::floor(d / 220)) - 1);
        }
    }
    return a;
}

} // namespace flaci
