// Correctness check and simulation of automata.
#pragma once
#include "core/automaton.h"

#include <QHash>

namespace flaci::automata {

/// Identifies a transition by its owning state and position; valid until the structure changes.
struct TransitionRef {
    int state = 0;
    int index = -1;

    bool isValid() const { return index >= 0; }
    bool operator==(const TransitionRef &) const = default;
};
const Transition *findTransition(const Automaton &automaton, const TransitionRef &ref);

/// Translatable message.
struct Message {
    QString key;
    QHash<QString, QString> parameters;

    bool isEmpty() const { return key.isEmpty(); }
    QString text() const;
};

struct TransitionCheck {
    bool error = false;
    QList<int> labels; ///< indices of the labels causing the error
};
struct StateCheck {
    bool error = false;
    QList<TransitionCheck> transitions;
};
struct CheckResult {
    bool correct = true;
    bool incomplete = false;  ///< the first problem is a missing transition, `message` asks to add it
    Message message;          ///< first problem, or the confirmation that everything is fine
    QList<StateCheck> states; ///< parallel to Automaton::states
};
CheckResult checkAutomaton(const Automaton &automaton, AutomatonType type);

/// Configuration of a machine. Which fields are used depends on the type of the automaton.
struct Configuration {
    int state = 0;
    QStringList input{};
    QStringList stack{}; ///< stack (top first) or the used part of the tape
    QStringList output{};
    int pointer = 0;     ///< position on the tape
    int lastPointer = 0; ///< position written by the previous step
    int transition = -1; ///< index of the transition taken next, -1 at the end
    int label = -1;
};
struct Trace {
    bool accept = false;
    QList<Configuration> items;
};
struct SimulationResult {
    QList<Trace> traces;
    Message message; ///< set if a limit was reached

    bool accepted() const;
};
/// Runs the automaton; throws Error without a start state.
SimulationResult simulate(const Automaton &automaton, AutomatonType type, const QStringList &input);

/// Key of an input in Automaton::acceptCache.
QString acceptKey(const QStringList &input);
/// Puts the input in front of the last inputs unless it is already listed.
void addToLastInputs(Automaton &automaton, const QStringList &input);

/// Random word over the alphabet that differs from `current`.
QStringList randomInput(const QStringList &alphabet, const QStringList &current);
/// Random word of the language (finite and pushdown automata); may take a while.
QStringList randomAcceptedInput(const Automaton &automaton, AutomatonType type, const QStringList &current);

} // namespace flaci::automata
