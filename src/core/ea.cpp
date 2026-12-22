#include "ea.h"

#include <QHash>
#include <QSet>
#include <functional>
#include <memory>
#include <vector>

namespace flaci {

namespace {

// ---------------------------------------------------------------------------------------------
// Linked representation (linkedEA.js): states reference their transitions in both directions.

struct LinkedState;

struct LinkedTransition {
    LinkedState *source = nullptr;
    LinkedState *target = nullptr;
    OrderedMap<QString, QString> labels;
    double x = 0;
    double y = 0;

    void add(const QString &label) { labels.set(label, label); }
};
using LinkedTransitionPtr = std::shared_ptr<LinkedTransition>;

struct LinkedState {
    int id = 0;
    QString name;
    bool start = false;
    bool final = false;
    double radius = 30;
    double x = 0;
    double y = 0;
    OrderedMap<int, LinkedTransitionPtr> out;
    OrderedMap<int, LinkedTransitionPtr> in;
    OrderedMap<int, LinkedState *> epsilonLead;
    bool noTrap = false;
    bool canReach = false;
};

struct LinkedAutomaton {
    QStringList alphabet;
    std::vector<std::unique_ptr<LinkedState>> states;
    LinkedState *start = nullptr;

    LinkedState *append()
    {
        states.push_back(std::make_unique<LinkedState>());
        return states.back().get();
    }
};

LinkedAutomaton link(const Automaton &a)
{
    LinkedAutomaton result;
    result.alphabet = a.alphabet;
    QHash<int, LinkedState *> known;
    int nextId = 1;

    std::function<LinkedState *(const State &)> append = [&](const State &source) {
        LinkedState *state = result.append();
        state->id = nextId++;
        state->name = source.name;
        state->start = source.start;
        state->final = source.final;
        state->radius = source.radius;
        state->x = source.x;
        state->y = source.y;
        if (source.start)
            result.start = state;
        known.insert(source.id, state);
        for (const Transition &old : source.transitions) {
            LinkedState *target = known.value(old.target);
            if (!target) {
                const State *targetState = a.stateById(old.target);
                if (!targetState)
                    throw Error(QStringLiteral("Transition to an unknown state"));
                target = append(*targetState);
            }
            auto transition = std::make_shared<LinkedTransition>();
            transition->source = state;
            transition->target = target;
            transition->x = old.x;
            transition->y = old.y;
            for (const Label &label : old.labels)
                transition->add(label.read);
            state->out.set(target->id, transition);
            target->in.set(state->id, transition);
        }
        return state;
    };

    const State *start = a.startState();
    if (!start)
        throw Error(QStringLiteral("The automaton has no start state"));
    append(*start);
    return result;
}

Automaton unlink(LinkedAutomaton &linked, bool keepTraps = false, bool keepUnreachable = false)
{
    std::function<void(LinkedState *)> markNoTrap = [&](LinkedState *state) {
        if (state->noTrap)
            return;
        state->noTrap = true;
        for (const auto &transition : state->in.values())
            markNoTrap(transition->source);
    };
    std::function<void(LinkedState *)> markReachable = [&](LinkedState *state) {
        if (state->canReach)
            return;
        state->canReach = true;
        for (const auto &transition : state->out.values())
            markReachable(transition->target);
    };
    if (!keepTraps) {
        for (const auto &state : linked.states)
            if (state->final)
                markNoTrap(state.get());
    }
    if (!keepUnreachable)
        markReachable(linked.start);

    const auto dropped = [&](const LinkedState *state) {
        return (!keepTraps && !state->noTrap) || (!keepUnreachable && !state->canReach);
    };
    Automaton result;
    result.alphabet = linked.alphabet;
    for (const auto &source : linked.states) {
        if (dropped(source.get()))
            continue;
        State state;
        state.id = source->id;
        state.name = source->name;
        state.start = source->start;
        state.final = source->final;
        state.radius = source->radius;
        state.x = source->x;
        state.y = source->y;
        for (const auto &old : source->out.values()) {
            if (dropped(old->target))
                continue;
            Transition transition;
            transition.source = source->id;
            transition.target = old->target->id;
            transition.x = old->x;
            transition.y = old->y;
            for (const QString &label : old->labels.values())
                transition.labels.append(Label::plain(label));
            state.transitions.append(transition);
        }
        result.states.append(state);
    }
    removeUnusedAutomatonStates(result);
    return result;
}

void removeSelfEpsilon(LinkedAutomaton &linked)
{
    for (const auto &state : linked.states) {
        LinkedTransitionPtr *loop = state->out.find(state->id);
        if (!loop)
            continue;
        const LinkedTransitionPtr transition = *loop;
        transition->labels.remove(QString());
        if (transition->labels.isEmpty()) {
            state->out.remove(state->id);
            state->in.remove(state->id);
        }
    }
}

void removeEpsilon(LinkedAutomaton &linked)
{
    const QString epsilon = QLatin1String("");
    removeSelfEpsilon(linked);
    for (const auto &state : linked.states)
        for (const auto &transition : state->in.values())
            if (transition->labels.contains(epsilon))
                state->epsilonLead.set(transition->source->id, transition->source);

    // every state that reaches a final state with epsilon only is final itself
    std::function<void(LinkedState *, QSet<int> &)> setFinal = [&](LinkedState *state, QSet<int> &stack) {
        state->final = true;
        if (state->epsilonLead.isEmpty() || stack.contains(state->id))
            return;
        stack.insert(state->id);
        for (LinkedState *lead : state->epsilonLead.values())
            setFinal(lead, stack);
        stack.remove(state->id);
    };
    for (const auto &state : linked.states) {
        if (state->final) {
            QSet<int> stack;
            setFinal(state.get(), stack);
        }
    }

    // redirect the outgoing transitions of a state to all states leading to it with epsilon
    OrderedMap<QString, LinkedTransitionPtr> bypass;
    std::function<void(const QList<LinkedTransitionPtr> &, LinkedState *, QSet<int> &)> redirect =
        [&](const QList<LinkedTransitionPtr> &outgoing, LinkedState *state, QSet<int> &stack) {
            if (state->epsilonLead.isEmpty() || stack.contains(state->id))
                return;
            stack.insert(state->id);
            for (LinkedState *source : state->epsilonLead.values()) {
                for (const LinkedTransitionPtr &transition : outgoing) {
                    const QString key = QStringLiteral("%1 %2").arg(source->id).arg(transition->target->id);
                    if (LinkedTransitionPtr *existing = bypass.find(key)) {
                        for (const QString &label : transition->labels.values())
                            (*existing)->add(label);
                    } else {
                        auto replacement = std::make_shared<LinkedTransition>();
                        replacement->source = source;
                        replacement->target = transition->target;
                        replacement->labels = transition->labels;
                        bypass.set(key, replacement);
                    }
                }
                redirect(outgoing, source, stack);
            }
            stack.remove(state->id);
        };
    for (const auto &state : linked.states) {
        if (state->epsilonLead.isEmpty())
            continue;
        QList<LinkedTransitionPtr> outgoing;
        for (const auto &transition : state->out.values()) {
            if (transition->labels.size() > 1 || !transition->labels.contains(epsilon)) {
                auto copy = std::make_shared<LinkedTransition>(*transition);
                copy->labels.remove(epsilon);
                outgoing.append(copy);
            }
        }
        if (!outgoing.isEmpty()) {
            QSet<int> stack;
            redirect(outgoing, state.get(), stack);
        }
    }

    for (const LinkedTransitionPtr &replacement : bypass.values()) {
        if (LinkedTransitionPtr *existing = replacement->source->out.find(replacement->target->id)) {
            for (const QString &label : replacement->labels.values())
                (*existing)->add(label);
        } else {
            replacement->source->out.set(replacement->target->id, replacement);
            replacement->target->in.set(replacement->source->id, replacement);
        }
    }
    for (const auto &state : linked.states) {
        for (const auto &transition : state->out.values()) {
            transition->labels.remove(epsilon);
            if (transition->labels.isEmpty())
                state->out.remove(transition->target->id);
        }
        for (const auto &transition : state->in.values()) {
            transition->labels.remove(epsilon);
            if (transition->labels.isEmpty())
                state->in.remove(transition->source->id);
        }
    }
}

// ---------------------------------------------------------------------------------------------

Transition makeTransition(int source, int target)
{
    Transition transition;
    transition.source = source;
    transition.target = target;
    return transition;
}

void sortLabels(QList<Label> &labels)
{
    std::stable_sort(labels.begin(), labels.end(),
                     [](const Label &a, const Label &b) { return a.read < b.read; });
}

void sortStatesById(Automaton &a)
{
    std::stable_sort(a.states.begin(), a.states.end(),
                     [](const State &x, const State &y) { return x.id < y.id; });
}

/// Shared implementation of completeDEA.js: routes all missing symbols into a trap state.
Automaton complete(Automaton a, bool mealy)
{
    int trap = -1;
    bool created = false;
    for (const State &state : std::as_const(a.states)) {
        if (state.final)
            continue;
        if (state.transitions.isEmpty()
            || (state.transitions.size() == 1 && state.transitions[0].target == state.id))
            trap = state.id;
    }
    if (trap == -1) {
        QString name = QStringLiteral("TRAP");
        const auto taken = [&a](const QString &candidate) {
            return std::any_of(a.states.cbegin(), a.states.cend(),
                               [&](const State &s) { return s.name == candidate; });
        };
        for (int counter = 1; taken(name); ++counter)
            name = QStringLiteral("TRAP%1").arg(counter);
        for (const State &state : std::as_const(a.states))
            trap = std::max(trap, state.id);
        ++trap;
        State state;
        state.id = trap;
        state.name = name;
        a.states.append(state);
        created = true;
    }

    for (State &state : a.states) {
        QStringList missing = a.alphabet;
        for (const Transition &transition : std::as_const(state.transitions))
            for (const Label &label : transition.labels)
                missing.removeOne(label.read);
        if (missing.isEmpty())
            continue;
        Transition *toTrap = nullptr;
        for (Transition &transition : state.transitions) {
            if (transition.target == trap) {
                toTrap = &transition;
                break;
            }
        }
        if (!toTrap) {
            state.transitions.append(makeTransition(state.id, trap));
            toTrap = &state.transitions.last();
        }
        for (const QString &symbol : std::as_const(missing))
            toTrap->labels.append(mealy ? Label::mealy(symbol, QString()) : Label::plain(symbol));
        sortLabels(toTrap->labels);
    }
    if (created)
        a = autoLayout(a, {.onlyState = trap});
    removeUnusedAutomatonStates(a);
    if (!mealy)
        sortStatesById(a);
    return a;
}

/// Renames the states in a canonical order so that isomorphic automata become identical.
Automaton canonicalise(Automaton a)
{
    for (State &state : a.states) {
        std::stable_sort(state.transitions.begin(), state.transitions.end(),
                         [](const Transition &x, const Transition &y) {
                             const auto key = [](const Transition &t) {
                                 QString text;
                                 for (const Label &label : t.labels)
                                     text += label.read + QLatin1Char('\n');
                                 return text;
                             };
                             return key(x) < key(y);
                         });
    }
    const State *start = nullptr;
    for (const State &state : std::as_const(a.states))
        if (state.start)
            start = &state;
    if (!start)
        return a;

    Automaton result;
    result.alphabet = a.alphabet;
    int counter = 0;
    QHash<int, int> renamed;
    const auto create = [&](const State &source, bool isStart) {
        State state;
        state.id = counter + 1;
        state.name = QStringLiteral("q%1").arg(counter);
        state.start = isStart;
        state.final = source.final;
        ++counter;
        result.states.append(state);
        renamed.insert(source.id, state.id);
    };
    create(*start, true);
    std::function<void(const State &)> visit = [&](const State &from) {
        for (const Transition &old : from.transitions) {
            const State *target = std::as_const(a).stateById(old.target);
            if (!target)
                continue;
            if (!renamed.contains(target->id)) {
                create(*target, false);
                visit(*target);
            }
            State *source = result.stateById(renamed.value(from.id));
            Transition transition = makeTransition(source->id, renamed.value(target->id));
            transition.labels = old.labels;
            source->transitions.append(transition);
        }
    };
    visit(*start);
    return result;
}

} // namespace

void removeUnusedAutomatonStates(Automaton &a)
{
    for (int i = 0; i < a.states.size(); ++i) {
        const State &state = std::as_const(a.states)[i];
        if (state.final)
            continue;
        bool used = std::any_of(state.transitions.cbegin(), state.transitions.cend(),
                                [&](const Transition &t) { return t.target != state.id; });
        for (int x = 0; x < a.states.size() && !used; ++x) {
            if (x == i)
                continue;
            const QList<Transition> &transitions = std::as_const(a.states)[x].transitions;
            used = std::any_of(transitions.cbegin(), transitions.cend(),
                               [&](const Transition &t) { return t.target == state.id; });
        }
        if (!used)
            a.states.removeAt(i--);
    }
}

Automaton completeDEA(Automaton automaton) { return complete(std::move(automaton), false); }
Automaton completeMealy(Automaton automaton) { return complete(std::move(automaton), true); }

Automaton minimalDEA(Automaton a, bool canonicalNames)
{
    removeUnusedAutomatonStates(a);
    const int count = int(a.states.size());

    // Table filling algorithm; only the lower triangle is used.
    std::vector<std::vector<bool>> marked(count, std::vector<bool>(count, false));
    for (int i = 0; i < count; ++i)
        for (int z = 0; z < count; ++z)
            marked[i][z] = z > i || a.states.at(i).final != a.states.at(z).final;

    QHash<int, int> indexOfId;
    for (int i = count - 1; i >= 0; --i)
        indexOfId.insert(a.states.at(i).id, i);
    const auto targetIndex = [&](const State &state, const QString &symbol) {
        for (const Transition &transition : state.transitions)
            if (transition.hasPlain(symbol) && indexOfId.contains(transition.target))
                return indexOfId.value(transition.target);
        return -1;
    };
    for (bool changed = true; changed;) {
        changed = false;
        for (int i = 0; i < count; ++i) {
            for (int z = 0; z < i; ++z) {
                if (marked[i][z])
                    continue;
                for (const QString &symbol : std::as_const(a.alphabet)) {
                    const int first = targetIndex(a.states.at(i), symbol);
                    const int second = targetIndex(a.states.at(z), symbol);
                    if (first == -1 || second == -1 || first == second)
                        continue;
                    if (marked[std::max(first, second)][std::min(first, second)]) {
                        marked[i][z] = true;
                        changed = true;
                    }
                }
            }
        }
    }

    // Merge the states of every unmarked pair.
    const auto mergeLabels = [](QList<Label> &into, const QList<Label> &from) {
        for (const Label &label : from)
            if (!into.contains(label))
                into.append(label);
    };
    for (int i = 0; i < count; ++i) {
        for (int z = 0; z < i; ++z) {
            if (marked[i][z])
                continue;
            State &keep = a.states[z];
            State &drop = a.states[i];
            for (Transition &transition : drop.transitions) {
                Transition *existing = nullptr;
                for (Transition &candidate : keep.transitions)
                    if (candidate.target == transition.target)
                        existing = &candidate;
                if (existing) {
                    mergeLabels(existing->labels, transition.labels);
                } else {
                    transition.source = keep.id;
                    keep.transitions.append(transition);
                }
            }
            keep.name += QLatin1Char('+') + drop.name;
            if (drop.start)
                keep.start = true;
            for (State &state : a.states) {
                int existing = -1;
                for (int t = 0; t < state.transitions.size(); ++t)
                    if (state.transitions.at(t).target == keep.id)
                        existing = t;
                for (int t = 0; t < state.transitions.size(); ++t) {
                    if (state.transitions.at(t).target != drop.id)
                        continue;
                    if (existing == -1) {
                        state.transitions[t].target = keep.id;
                    } else {
                        const QList<Label> labels = state.transitions.at(t).labels;
                        mergeLabels(state.transitions[existing].labels, labels);
                        state.transitions.removeAt(t);
                        if (existing > t)
                            --existing;
                        --t;
                    }
                }
            }
            drop.id = -1;
        }
    }
    a.states.removeIf([](const State &state) { return state.id == -1; });
    js::sort(a.alphabet);
    sortStatesById(a);
    for (State &state : a.states)
        for (Transition &transition : state.transitions)
            sortLabels(transition.labels);
    return canonicalNames ? canonicalise(a) : a;
}

Automaton removeEpsilonNEA(const Automaton &automaton)
{
    LinkedAutomaton linked = link(automaton);
    removeEpsilon(linked);
    return unlink(linked, true, true);
}

Automaton cleanupNEA(const Automaton &automaton)
{
    LinkedAutomaton linked = link(automaton);
    removeSelfEpsilon(linked);
    return unlink(linked);
}

Automaton neaToDea(const Automaton &automaton)
{
    LinkedAutomaton nea = link(automaton);
    removeEpsilon(nea);

    LinkedAutomaton dea;
    dea.alphabet = nea.alphabet;
    QHash<QString, LinkedState *> known;
    int nextId = 1;
    std::function<LinkedState *(const QList<LinkedState *> &)> build =
        [&](const QList<LinkedState *> &members) -> LinkedState * {
        QString name;
        for (const LinkedState *member : members)
            name = name.isEmpty() ? member->name : name + QLatin1Char('+') + member->name;
        if (LinkedState *existing = known.value(name))
            return existing;
        LinkedState *state = dea.append();
        state->id = nextId++;
        state->name = name;
        state->start = members.size() == 1 && members[0]->start;
        state->final = std::any_of(members.cbegin(), members.cend(),
                                   [](const LinkedState *member) { return member->final; });
        state->radius = members[0]->radius;
        known.insert(name, state);

        OrderedMap<QString, QList<LinkedState *>> targets;
        for (const LinkedState *member : members) {
            for (const auto &transition : member->out.values()) {
                for (const QString &label : transition->labels.values()) {
                    if (auto *list = targets.find(label))
                        list->append(transition->target);
                    else
                        targets.set(label, {transition->target});
                }
            }
        }
        for (auto [label, reached] : targets.items()) {
            std::stable_sort(reached.begin(), reached.end(),
                             [](const LinkedState *a, const LinkedState *b) { return a->name < b->name; });
            reached.erase(std::unique(reached.begin(), reached.end()), reached.end());
            LinkedState *target = build(reached);
            if (LinkedTransitionPtr *existing = state->out.find(target->id)) {
                (*existing)->add(label);
            } else {
                auto transition = std::make_shared<LinkedTransition>();
                transition->source = state;
                transition->target = target;
                transition->add(label);
                state->out.set(target->id, transition);
                target->in.set(state->id, transition);
            }
        }
        return state;
    };
    dea.start = build({nea.start});
    return completeDEA(unlink(dea, true));
}

Automaton removeTrapStates(const Automaton &automaton)
{
    Automaton a = automaton;
    QSet<int> keep;
    std::function<void(int)> markIncoming = [&](int id) {
        QList<int> incoming;
        for (const State &state : std::as_const(a.states)) {
            const bool leads = std::any_of(state.transitions.cbegin(), state.transitions.cend(),
                                           [&](const Transition &t) { return t.target == id; });
            if (leads && !keep.contains(state.id))
                incoming.append(state.id);
        }
        for (int source : std::as_const(incoming))
            keep.insert(source);
        for (int source : std::as_const(incoming))
            markIncoming(source);
    };
    for (const State &state : std::as_const(a.states)) {
        if (state.final) {
            keep.insert(state.id);
            markIncoming(state.id);
        }
    }
    a.states.removeIf([&](const State &state) { return !keep.contains(state.id); });
    for (State &state : a.states)
        state.transitions.removeIf([&](const Transition &t) { return !keep.contains(t.target); });
    return a;
}

Automaton deleteUnusedStates(const Automaton &automaton)
{
    Automaton a = automaton;
    QList<int> used;
    for (const State &state : std::as_const(a.states))
        if (state.start)
            used = {state.id};
    for (int i = 0; i < used.size(); ++i)
        for (const Transition &transition : std::as_const(a).stateById(used[i])->transitions)
            if (!used.contains(transition.target) && std::as_const(a).stateById(transition.target))
                used.append(transition.target);
    a.states.removeIf([&](const State &state) { return !used.contains(state.id); });
    return a;
}

Automaton combineEA(const Automaton &first, const Automaton &second)
{
    Automaton a1 = first;
    Automaton a2 = second;

    // Give each automaton the symbols only known to the other one, leading into a trap state.
    const auto extend = [](Automaton &target, const Automaton &source) {
        const int trap = target.maxId() + 1;
        bool created = false;
        if (target.alphabet.isEmpty())
            return;
        for (const QString &symbol : source.alphabet) {
            if (target.alphabet.contains(symbol))
                continue;
            target.alphabet.append(symbol);
            if (!created) {
                State state;
                state.id = trap;
                state.name = QStringLiteral("Trap");
                target.states.append(state);
                created = true;
            }
            for (State &state : target.states) {
                if (state.id == trap)
                    continue;
                Transition *toTrap = nullptr;
                for (Transition &transition : state.transitions) {
                    if (transition.target == trap) {
                        toTrap = &transition;
                        break;
                    }
                }
                if (!toTrap) {
                    state.transitions.append(makeTransition(state.id, trap));
                    toTrap = &state.transitions.last();
                }
                toTrap->labels.append(Label::plain(symbol));
            }
        }
        if (created) {
            Transition loop = makeTransition(trap, trap);
            for (const QString &symbol : std::as_const(target.alphabet))
                loop.labels.append(Label::plain(symbol));
            target.stateById(trap)->transitions.append(loop);
        }
    };
    extend(a1, a2);
    extend(a2, a1);

    // Product automaton
    Automaton result;
    result.alphabet = a1.alphabet;
    const int width = int(a2.states.size());
    int id = 0;
    for (const State &s1 : std::as_const(a1.states)) {
        for (const State &s2 : std::as_const(a2.states)) {
            State state;
            state.id = ++id;
            state.name = s1.name + QLatin1Char('-') + s2.name;
            state.final = s1.final && s2.final;
            state.start = s1.start && s2.start;
            result.states.append(state);
        }
    }
    const auto indexOf = [](const Automaton &a, int stateId) {
        for (int i = 0; i < a.states.size(); ++i)
            if (a.states[i].id == stateId)
                return i;
        throw Error(QStringLiteral("Transition to an unknown state"));
    };
    for (int i = 0; i < result.states.size(); ++i) {
        State &state = result.states[i];
        const State &s1 = a1.states.at(i / width);
        const State &s2 = a2.states.at(i % width);
        for (const QString &symbol : std::as_const(result.alphabet)) {
            for (const Transition &t1 : s1.transitions) {
                if (!t1.hasPlain(symbol))
                    continue;
                for (const Transition &t2 : s2.transitions) {
                    if (!t2.hasPlain(symbol))
                        continue;
                    const int target = indexOf(a1, t1.target) * width + indexOf(a2, t2.target) + 1;
                    Transition *existing = nullptr;
                    for (Transition &candidate : state.transitions) {
                        if (candidate.target == target) {
                            existing = &candidate;
                            break;
                        }
                    }
                    if (!existing) {
                        state.transitions.append(makeTransition(state.id, target));
                        existing = &state.transitions.last();
                    }
                    if (!existing->hasPlain(symbol))
                        existing->labels.append(Label::plain(symbol));
                }
            }
        }
    }
    return result;
}

Automaton build6from7tupleKA(Automaton automaton)
{
    const auto freeName = [&automaton](QString name) {
        while (std::any_of(automaton.states.cbegin(), automaton.states.cend(),
                           [&](const State &s) { return s.name == name; }))
            name += QLatin1Char('_');
        return name;
    };
    const QString startName = freeName(QStringLiteral("START"));
    const QString endName = freeName(QStringLiteral("END"));

    QString bottom;
    for (const QString &candidate : {QStringLiteral("#"), QStringLiteral("$"), QStringLiteral("§"),
                                     QStringLiteral("%"), QStringLiteral("!"), QStringLiteral("°"),
                                     QStringLiteral("@"), QStringLiteral("*"), QStringLiteral("+"),
                                     QStringLiteral("XYZ")}) {
        if (!automaton.stackAlphabet.contains(candidate)) {
            bottom = candidate;
            break;
        }
    }
    if (bottom.isEmpty())
        throw Error(QStringLiteral("No unused stack symbol left"));
    automaton.stackAlphabet.prepend(bottom);

    const int maxId = automaton.maxId();
    State end;
    end.id = maxId + 1;
    end.name = endName;
    end.final = true;
    automaton.states.append(end);

    // every final state (including the new one) empties the stack in the new end state
    for (State &state : automaton.states) {
        if (!state.final)
            continue;
        Transition transition = makeTransition(state.id, end.id);
        for (const QString &symbol : std::as_const(automaton.stackAlphabet))
            transition.labels.append(Label::stack(symbol, QString(), {}));
        state.transitions.append(transition);
        if (state.id != end.id)
            state.final = false;
    }

    int oldStart = -1;
    for (State &state : automaton.states) {
        if (state.start) {
            oldStart = state.id;
            state.start = false;
        }
    }
    if (oldStart == -1)
        throw Error(QStringLiteral("The automaton has no start state"));

    State start;
    start.id = maxId + 2;
    start.name = startName;
    start.start = true;
    Transition transition = makeTransition(start.id, oldStart);
    transition.labels.append(Label::stack(
        automaton.stackAlphabet[0], QString(),
        automaton.stackAlphabet.size() > 1
            ? QStringList{automaton.stackAlphabet[1], automaton.stackAlphabet[0]}
            : QStringList{automaton.stackAlphabet[0]}));
    start.transitions.append(transition);
    automaton.states.append(start);

    automaton = autoLayout(automaton, {.onlyState = start.id});
    return autoLayout(automaton, {.onlyState = end.id});
}

} // namespace flaci
