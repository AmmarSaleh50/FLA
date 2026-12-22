#include "simulation.h"
#include "core/ea.h"
#include "core/grammar.h"
#include "core/i18n.h"
#include "core/js.h"

#include <cmath>
#include <functional>
#include <optional>
#include <ranges>

namespace flaci::automata {

namespace {

constexpr int MaxSteps = 200;
constexpr int MaxMachines = 50;
constexpr int MaxTuringSteps = 500;
constexpr int MaxLastInputs = 20;
constexpr int RandomAttempts = 10;

Message stepsMessage(int steps)
{
    return {QStringLiteral("AUTOEDIT.SIMULATIONTERMINATEDSTEPS"),
            {{QStringLiteral("STEPS"), QString::number(steps)}}};
}

struct Use {
    int transition;
    int label;
};

/// Collects the problems of an automaton; only the first one gets a message.
class Checker {
public:
    Checker(const Automaton &automaton, AutomatonType type) : m_automaton(automaton), m_type(type) {}

    CheckResult run()
    {
        bool hasFinalState = false;
        for (const State &state : m_automaton.states) {
            m_result.states.append({false, QList<TransitionCheck>(state.transitions.size())});
            hasFinalState = hasFinalState || state.final;
            // the order decides which problem is reported first
            const bool emptyFirst = m_type == AutomatonType::DKA || m_type == AutomatonType::TM;
            if (emptyFirst)
                checkEmptyTransitions(state);
            checkSymbols(state);
            if (!emptyFirst)
                checkEmptyTransitions(state);
        }
        if (m_type != AutomatonType::MEALY && m_type != AutomatonType::MOORE && !hasFinalState) {
            m_result.correct = false;
            report({QStringLiteral("ERRORS.NOFINALSTATE"), {}});
        }
        if (m_result.correct)
            report({QStringLiteral("AUTOEDIT.CHECKOK"), {}});
        return m_result;
    }

private:
    void report(const Message &message, bool incomplete = false)
    {
        if (!m_result.message.isEmpty())
            return;
        m_result.message = message;
        m_result.incomplete = incomplete;
    }

    void checkSymbols(const State &state)
    {
        switch (m_type) {
        case AutomatonType::NEA:
        case AutomatonType::NKA:
            return;
        case AutomatonType::DEA:
        case AutomatonType::MOORE:
        case AutomatonType::MEALY:
            for (const QString &symbol : m_automaton.alphabet) {
                const QList<Use> uses = usesOf(state, [&](const Label &l) { return l.read == symbol; });
                reportAmbiguity(state, symbol, uses);
                if (uses.isEmpty() && !m_automaton.allowPartial) {
                    m_result.correct = false;
                    m_result.states.last().error = true;
                    report({QStringLiteral("AUTOEDIT.CHECKASKTOCOMPLETE"), {}}, true);
                }
            }
            return;
        case AutomatonType::TM:
            for (const QString &symbol : m_automaton.stackAlphabet)
                reportAmbiguity(state, symbol,
                                usesOf(state, [&](const Label &l) { return l.read == symbol; }));
            return;
        case AutomatonType::DKA:
            for (const QString &top : m_automaton.stackAlphabet) {
                for (const QString &symbol : m_automaton.alphabet) {
                    const QList<Use> uses = usesOf(state, [&](const Label &l) {
                        return l.top == top && (l.read == symbol || l.read.isEmpty());
                    });
                    reportAmbiguity(uses,
                                    {QStringLiteral("ERRORS.MULTIPLEUSETRANSITION"),
                                     {{QStringLiteral("STACK"), top},
                                      {QStringLiteral("CHAR"), symbol},
                                      {QStringLiteral("STATE"), state.name}}});
                }
            }
            return;
        }
    }

    template <typename Predicate>
    QList<Use> usesOf(const State &state, Predicate matches) const
    {
        QList<Use> uses;
        const bool oncePerTransition = m_type == AutomatonType::DEA || m_type == AutomatonType::MOORE;
        for (const auto [t, transition] : std::views::enumerate(std::as_const(state.transitions))) {
            const QList<Label> &labels = transition.labels;
            for (const auto [l, label] : std::views::enumerate(std::as_const(labels))) {
                if (!matches(label))
                    continue;
                uses.append({int(t), int(l)});
                if (oncePerTransition)
                    break;
            }
        }
        return uses;
    }

    void reportAmbiguity(const State &state, const QString &symbol, const QList<Use> &uses)
    {
        reportAmbiguity(uses,
                        {QStringLiteral("ERRORS.TOOMANYCHARSTRANSITION"),
                         {{QStringLiteral("CHAR"), symbol}, {QStringLiteral("STATE"), state.name}}});
    }

    void reportAmbiguity(const QList<Use> &uses, const Message &message)
    {
        if (uses.size() < 2)
            return;
        StateCheck &check = m_result.states.last();
        for (const Use &use : uses) {
            check.transitions[use.transition].error = true;
            check.transitions[use.transition].labels.append(use.label);
        }
        check.error = true;
        m_result.correct = false;
        report(message);
    }

    void checkEmptyTransitions(const State &state)
    {
        StateCheck &check = m_result.states.last();
        for (int t = 0; t < state.transitions.size(); ++t) {
            if (!state.transitions[t].labels.isEmpty())
                continue;
            m_result.correct = false;
            check.error = true;
            check.transitions[t].error = true;
            report({QStringLiteral("ERRORS.EMPTYTRANSITION"), {}});
        }
    }

    const Automaton &m_automaton;
    AutomatonType m_type;
    CheckResult m_result;
};

const State &targetOf(const Automaton &automaton, const Transition &transition)
{
    const State *state = automaton.stateById(transition.target);
    if (!state)
        throw Error(T("ERRORS.FILEREADERROR"));
    return *state;
}

/// First label fulfilling the predicate, stored in the configuration. Null if there is none.
template <typename Predicate>
const Label *takeTransition(const State &state, Configuration &configuration, Predicate matches)
{
    for (const auto [t, transition] : std::views::enumerate(std::as_const(state.transitions))) {
        const QList<Label> &labels = transition.labels;
        for (const auto [l, label] : std::views::enumerate(std::as_const(labels))) {
            if (matches(label)) {
                configuration.transition = t;
                configuration.label = l;
                return &label;
            }
        }
    }
    return nullptr;
}

QStringList initialStack(const Automaton &automaton)
{
    return {automaton.stackAlphabet.value(0, QStringLiteral("?"))};
}

/// DEA, Mealy and Moore machines.
Trace simulateDeterministic(const Automaton &automaton, AutomatonType type, const State *state, QStringList input)
{
    Trace trace;
    QStringList output;
    while (true) {
        if (type == AutomatonType::MOORE && !state->output.isEmpty())
            output.append(state->output);
        trace.items.append({.state = state->id, .input = input, .output = output});
        if (input.isEmpty()) {
            trace.accept = type != AutomatonType::DEA || state->final;
            return trace;
        }
        const QString symbol = input.takeFirst();
        const Label *label =
            takeTransition(*state, trace.items.last(), [&](const Label &l) { return l.read == symbol; });
        if (!label)
            return trace;
        if (type == AutomatonType::MEALY && !label->write.isEmpty())
            output.append(label->write);
        state = &targetOf(automaton, state->transitions[trace.items.last().transition]);
    }
}

SimulationResult simulateDKA(const Automaton &automaton, const State *state, QStringList input)
{
    SimulationResult result;
    Trace trace;
    QStringList stack = initialStack(automaton);
    int epsilonSteps = 0;
    while (true) {
        trace.items.append({.state = state->id, .input = input, .stack = stack});
        if (input.isEmpty() && state->final) {
            trace.accept = true;
            break;
        }
        if (stack.isEmpty())
            break;
        const QString top = stack.first();
        const Label *label = takeTransition(*state, trace.items.last(), [&](const Label &l) {
            return l.top == top && (l.read.isEmpty() || (!input.isEmpty() && l.read == input.first()));
        });
        if (!label)
            break;
        if (!label->read.isEmpty()) {
            input.removeFirst();
            epsilonSteps = 0;
        } else if (++epsilonSteps > MaxSteps) {
            // the automaton may run forever without reading anything
            trace.items.last().transition = trace.items.last().label = -1;
            result.message = stepsMessage(MaxSteps);
            break;
        }
        stack = label->push + stack.mid(1);
        state = &targetOf(automaton, state->transitions[trace.items.last().transition]);
    }
    result.traces.append(trace);
    return result;
}

struct Machine {
    const State *state = nullptr;
    QStringList input;
    QStringList stack;
    int step = 0;
    bool stopped = false;
};
struct Successor {
    int transition;
    int label;
    Machine machine;
};

QList<Successor> successorsNEA(const Automaton &automaton, const Machine &machine)
{
    QList<Successor> result;
    for (const auto [t, transition] : std::views::enumerate(machine.state->transitions)) {
        for (int l = int(transition.labels.size()) - 1; l >= 0; --l) { // epsilon is sorted first, but used last
            const QString &read = transition.labels[l].read;
            if (!read.isEmpty() && (machine.input.isEmpty() || read != machine.input.first()))
                continue;
            result.append({int(t), l,
                           {&targetOf(automaton, transition), read.isEmpty() ? machine.input : machine.input.mid(1),
                            {}, machine.step + 1}});
        }
    }
    return result;
}

QList<Successor> successorsNKA(const Automaton &automaton, const Machine &machine)
{
    QList<Successor> result;
    const QString top = machine.stack.value(0);
    for (const auto [t, transition] : std::views::enumerate(std::as_const(machine.state->transitions))) {
        for (const auto [l, label] : std::views::enumerate(transition.labels)) {
            if (label.top != top
                || (!label.read.isEmpty() && (machine.input.isEmpty() || label.read != machine.input.first())))
                continue;
            result.append({int(t), int(l),
                           {&targetOf(automaton, transition),
                            label.read.isEmpty() ? machine.input : machine.input.mid(1),
                            label.push + machine.stack.mid(1), machine.step + 1}});
        }
    }
    return result;
}

/// Follows all alternatives at once; every further alternative of a configuration starts a new machine.
SimulationResult simulateNondeterministic(const Automaton &automaton, const Machine &first,
                                          QList<Successor> (*successorsOf)(const Automaton &, const Machine &))
{
    SimulationResult result;
    const auto report = [&result](const Message &message) {
        if (result.message.isEmpty())
            result.message = message;
    };
    QList<Machine> machines{first};
    result.traces.append(Trace{});
    for (bool changed = true; changed;) {
        changed = false;
        for (int i = 0; i < machines.size(); ++i) { // machines added on the way are simulated as well
            const Machine machine = machines[i];
            if (machine.stopped)
                continue;
            result.traces[i].items.append(
                {.state = machine.state->id, .input = machine.input, .stack = machine.stack});
            const bool accept = machine.input.isEmpty() && machine.state->final;
            result.traces[i].accept = accept;
            if (machine.step > MaxSteps) {
                report(stepsMessage(MaxSteps));
                continue;
            }
            bool continued = false;
            for (const Successor &next : successorsOf(automaton, machine)) {
                if (!continued && !accept) {
                    Configuration &current = result.traces[i].items.last();
                    current.transition = next.transition;
                    current.label = next.label;
                    machines[i] = next.machine;
                    continued = changed = true;
                } else if (machines.size() > MaxMachines) {
                    report({QStringLiteral("AUTOEDIT.SIMULATIONTERMINATEDMACHINES"), {}});
                } else {
                    Trace trace{false, result.traces[i].items.mid(0, machine.step + 1)};
                    trace.items.last().transition = next.transition;
                    trace.items.last().label = next.label;
                    result.traces.append(trace);
                    machines.append(next.machine);
                    changed = true;
                }
            }
            if (!continued)
                machines[i].stopped = true;
        }
    }
    return result;
}

SimulationResult simulateTM(const Automaton &automaton, const State *state, const QStringList &input)
{
    // The tape has 2000 cells with the input in the middle. Only written cells are stored; as 500 steps cannot
    // reach the ends, no bounds are needed.
    constexpr int Origin = 1000;
    const QString blank = automaton.stackAlphabet.value(0);
    QHash<int, QString> tape;
    for (const auto [i, symbol] : std::views::enumerate(input))
        tape.insert(Origin + i, symbol);
    const QHash<int, QString> initialTape = tape;

    struct Write {
        int position;
        QString symbol;
    };
    SimulationResult result;
    Trace trace;
    QList<Write> writes;
    int pointer = Origin;
    int lastPointer = Origin;
    int from = Origin;
    int to = Origin + int(input.size());
    while (true) {
        if (trace.items.size() >= MaxTuringSteps) {
            result.message = stepsMessage(MaxTuringSteps);
            break;
        }
        trace.items.append({.state = state->id, .pointer = pointer, .lastPointer = lastPointer});
        const QString symbol = tape.value(pointer, blank);
        const Label *label =
            takeTransition(*state, trace.items.last(), [&](const Label &l) { return l.read == symbol; });
        if (!label) {
            trace.accept = state->final;
            break;
        }
        tape.insert(pointer, label->write);
        writes.append({pointer, label->write});
        lastPointer = pointer;
        if (label->move == QLatin1String("L"))
            --pointer;
        else if (label->move == QLatin1String("R"))
            ++pointer;
        from = std::min(from, pointer);
        to = std::max(to, pointer);
        state = &targetOf(automaton, state->transitions[trace.items.last().transition]);
    }

    // Show the visited part of the tape with one more cell on both sides.
    QStringList window;
    for (int position = from - 1; position <= to + 1; ++position)
        window.append(initialTape.value(position, blank));
    for (int i = 0; i < trace.items.size(); ++i) {
        if (i > 0)
            window[writes[i - 1].position - from + 1] = writes[i - 1].symbol;
        trace.items[i].stack = window;
        trace.items[i].pointer -= from - 1;
        trace.items[i].lastPointer -= from - 1;
    }
    result.traces.append(trace);
    return result;
}

} // namespace

QString Message::text() const { return T(key, parameters); }

const Transition *findTransition(const Automaton &automaton, const TransitionRef &ref)
{
    const State *state = ref.isValid() ? automaton.stateById(ref.state) : nullptr;
    return state && ref.index < state->transitions.size() ? &state->transitions[ref.index] : nullptr;
}

CheckResult checkAutomaton(const Automaton &automaton, AutomatonType type) { return Checker(automaton, type).run(); }

bool SimulationResult::accepted() const
{
    return std::any_of(traces.cbegin(), traces.cend(), [](const Trace &trace) { return trace.accept; });
}

SimulationResult simulate(const Automaton &automaton, AutomatonType type, const QStringList &input)
{
    const State *start = automaton.startState();
    if (!start)
        throw Error(QStringLiteral("The automaton has no start state"));
    switch (type) {
    case AutomatonType::DEA:
    case AutomatonType::MEALY:
    case AutomatonType::MOORE:
        return {{simulateDeterministic(automaton, type, start, input)}, {}};
    case AutomatonType::DKA: return simulateDKA(automaton, start, input);
    case AutomatonType::NEA: return simulateNondeterministic(automaton, {start, input, {}}, successorsNEA);
    case AutomatonType::NKA:
        return simulateNondeterministic(automaton, {start, input, initialStack(automaton)}, successorsNKA);
    case AutomatonType::TM: return simulateTM(automaton, start, input);
    }
    return {};
}

QString acceptKey(const QStringList &input) { return input.join(QChar(0xB0)); }

void addToLastInputs(Automaton &automaton, const QStringList &input)
{
    if (!automaton.lastInputs.contains(input))
        automaton.lastInputs.prepend(input);
    if (automaton.lastInputs.size() > MaxLastInputs)
        automaton.lastInputs.resize(MaxLastInputs);
}

QStringList randomInput(const QStringList &alphabet, const QStringList &current)
{
    if (alphabet.isEmpty())
        return current;
    for (int attempt = 0; attempt < RandomAttempts; ++attempt) {
        QStringList word;
        const int length = int(std::ceil(js::random() * js::random() * 20));
        for (int i = 0; i < length; ++i)
            word.append(alphabet[js::randomInt(int(alphabet.size()))]);
        if (word != current)
            return word;
    }
    return current;
}

QStringList randomAcceptedInput(const Automaton &automaton, AutomatonType type, const QStringList &current)
{
    if (!isFinite(type) && !isPushdown(type))
        return current;
    const QString text = isFinite(type) ? cleanupGrammar(eaToGrammar(automaton))
                                        : removeChainsGrammar(cleanupGrammar(kaToGrammar(automaton)));
    const Grammar grammar = parseBNF(text);
    for (int attempt = 0; attempt < RandomAttempts; ++attempt) {
        const QStringList word = randomWord(grammar.rules);
        if (word != current)
            return word;
    }
    return current;
}

} // namespace flaci::automata
