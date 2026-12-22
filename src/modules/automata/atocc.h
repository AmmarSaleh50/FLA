// Import of automata saved by the older program AtoCC (XML).
#pragma once
#include "core/automaton.h"

namespace flaci::automata {

struct AtoccAutomaton {
    AutomatonType type = AutomatonType::DEA;
    Automaton automaton; ///< all states at the origin, needs a layout
};
bool isAtoccFile(const QByteArray &data);
/// Throws Error if the file is damaged or contains another kind of automaton.
AtoccAutomaton parseAtocc(const QByteArray &data);

} // namespace flaci::automata
