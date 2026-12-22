// Transformations on automata (ports of libs/transformations/*.js).
#pragma once
#include "automaton.h"

namespace flaci {

struct LayoutOptions {
    bool rename = false;          ///< rename the states q0, q1, …
    bool transitionsOnly = false; ///< keep the states, only bend the transitions
    int onlyState = 0;            ///< place just this state (0 = all)
};

Automaton autoLayout(const Automaton &automaton, const LayoutOptions &options = {});

/// Disables the (randomised, slow) layout while alive; used when only structure matters.
class LayoutSuspender {
public:
    LayoutSuspender();
    ~LayoutSuspender();
    static bool active();
private:
    bool m_previous;
};

void removeUnusedAutomatonStates(Automaton &automaton);
Automaton completeDEA(Automaton automaton);
Automaton completeMealy(Automaton automaton);
Automaton minimalDEA(Automaton automaton, bool canonicalNames = false);
Automaton removeEpsilonNEA(const Automaton &automaton);
Automaton cleanupNEA(const Automaton &automaton);
Automaton neaToDea(const Automaton &automaton);
Automaton removeTrapStates(const Automaton &automaton);
Automaton deleteUnusedStates(const Automaton &automaton);
Automaton combineEA(const Automaton &first, const Automaton &second);
Automaton build6from7tupleKA(Automaton automaton);

QString eaToGrammar(const Automaton &automaton);
QString kaToGrammar(const Automaton &automaton);
QString eaToRegex(const Automaton &automaton);
QString automatonToLatex(const Automaton &automaton, AutomatonType type, const QString &name);

} // namespace flaci
