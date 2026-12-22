// Curves, arrow heads and label positions of transitions.
#pragma once
#include "core/automaton.h"

#include <array>

namespace flaci::automata {

struct TransitionGeometry {
    std::array<QPointF, 2> control; ///< control points of the Bézier curve between the state centres
    /// 0: tip at the target, 1: base centre, 2/3: base corners; 4-7: the same at the source
    std::array<QPointF, 8> arrow;
    QPointF text;
    Qt::Alignment textAlign = Qt::AlignCenter; ///< side of `text` where the label grows from
};

/// Geometry of all transitions: geometry[state index][transition index].
using AutomatonGeometry = QList<QList<TransitionGeometry>>;

double angle(const QPointF &from, const QPointF &to); ///< in radians
QPointF pointOnBezier(const QPointF &start, const QPointF &end, const QPointF &control1, const QPointF &control2,
                      double t);
TransitionGeometry transitionGeometry(const State &source, const State &target, const Transition &transition);
/// Throws Error if a transition leads to an unknown state.
AutomatonGeometry automatonGeometry(const Automaton &automaton);

} // namespace flaci::automata
