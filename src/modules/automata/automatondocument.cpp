#include "automatondocument.h"
#include "core/i18n.h"
#include "core/js.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <cmath>

namespace flaci::automata {

namespace {

constexpr int MaxHistory = 50;
constexpr double ParallelBend = 50; ///< keeps two opposite transitions apart
constexpr double LoopBend = -150;   ///< loops are created above their state

Label::Shape labelShape(AutomatonType type)
{
    switch (type) {
    case AutomatonType::MEALY: return Label::Mealy;
    case AutomatonType::DKA:
    case AutomatonType::NKA: return Label::Stack;
    case AutomatonType::TM: return Label::Tape;
    default: return Label::Plain;
    }
}

void sortLabels(QList<Label> &labels)
{
    std::stable_sort(labels.begin(), labels.end(), [](const Label &a, const Label &b) { return a.read < b.read; });
}

void keepSymbols(QStringList &word, const QStringList &alphabet)
{
    word.removeIf([&](const QString &symbol) { return !alphabet.contains(symbol); });
}

QString alternativeName(const QString &name)
{
    // the original changes the last letter: a -> b -> c, everything else gets an "a" appended
    if (name.isEmpty())
        return QStringLiteral("qa");
    if (name.endsWith(QLatin1Char('a')))
        return name.chopped(1) + QLatin1Char('b');
    if (name.endsWith(QLatin1Char('b')))
        return name.chopped(1) + QLatin1Char('c');
    return name + QLatin1Char('a');
}

} // namespace

const QList<QStringList> &inputAlphabets()
{
    static const QList<QStringList> alphabets = [] {
        QList<QStringList> result{{QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")}, {}, {}, {}};
        for (char c = 'a'; c <= 'z'; ++c)
            result[1].append(QString(QLatin1Char(c)));
        for (char c = '0'; c <= '9'; ++c)
            result[2].append(QString(QLatin1Char(c)));
        for (char16_t c : u"\u2665\u2708\u2709\u270E\u2716\u2744")
            if (c)
                result[3].append(QString(QChar(c)));
        return result;
    }();
    return alphabets;
}

const QList<QStringList> &stackAlphabets()
{
    static const QList<QStringList> alphabets{
        {QStringLiteral("|")},
        {QStringLiteral("0"), QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")},
        QStringList{QStringLiteral("$")} + inputAlphabets()[2],
        QStringList{QString(QChar(0x25CF))} + inputAlphabets()[3]};
    return alphabets;
}

AutomatonDocument::AutomatonDocument(const QString &json, AutomatonType type, QObject *parent)
    : QObject(parent), m_type(type)
{
    const QJsonObject object = QJsonDocument::fromJson(json.toUtf8()).object();
    Automaton automaton = Automaton::fromJson(object);
    if (!object.contains(QStringLiteral("Alphabet")))
        automaton.alphabet = inputAlphabets()[0];
    const bool mayBeEmpty = m_type == AutomatonType::MEALY || m_type == AutomatonType::MOORE;
    if (automaton.stackAlphabet.isEmpty() && !(mayBeEmpty && object.contains(QStringLiteral("StackAlphabet"))))
        automaton.stackAlphabet = stackAlphabets()[0];
    adopt(std::move(automaton));
    if (!object.contains(QStringLiteral("States")))
        appendState({});
    m_geometry = automatonGeometry(m_automaton);
    m_check = checkAutomaton(m_automaton, m_type);
    remember();
}

void AutomatonDocument::adopt(Automaton automaton)
{
    for (State &state : automaton.states) {
        state.x = std::trunc(state.x);
        state.y = std::trunc(state.y);
        state.radius = std::trunc(state.radius);
        for (Transition &transition : state.transitions) {
            transition.source = state.id;
            transition.x = std::trunc(transition.x);
            transition.y = std::trunc(transition.y);
        }
    }
    const AutomatonGeometry geometry = automatonGeometry(automaton); // throws if a target is missing
    m_automaton = std::move(automaton);
    m_geometry = geometry;
    normaliseAlphabets();
}

// --- alphabets --------------------------------------------------------------------------------------

void AutomatonDocument::normaliseAlphabets()
{
    Automaton &a = m_automaton;
    a.alphabet.removeAll(QString());
    a.alphabet.removeDuplicates();
    if (m_type == AutomatonType::TM) { // the tape contains the input
        if (a.stackAlphabet.isEmpty())
            a.stackAlphabet.append(QStringLiteral("$"));
        a.stackAlphabet += a.alphabet;
    }
    for (const State &state : std::as_const(a.states)) { // outputs extend the output alphabet
        if (m_type == AutomatonType::MOORE)
            a.stackAlphabet.append(state.output);
        if (m_type == AutomatonType::MEALY)
            for (const Transition &transition : state.transitions)
                for (const Label &label : transition.labels)
                    a.stackAlphabet.append(label.write);
    }
    a.stackAlphabet.removeAll(QString());
    a.stackAlphabet.removeDuplicates();

    keepSymbols(a.simulationInput, a.alphabet);
    for (QStringList &input : a.lastInputs)
        keepSymbols(input, a.alphabet);
    a.lastInputs.removeAll(QStringList());
    removeInvalidLabels();
}

void AutomatonDocument::removeInvalidLabels()
{
    const auto known = [](const QStringList &alphabet, const QString &symbol) {
        return symbol.isEmpty() || alphabet.contains(symbol);
    };
    const Automaton &a = m_automaton;
    const Label::Shape shape = labelShape(m_type);
    const auto invalid = [&](const Label &label) {
        if (label.shape != shape)
            return true;
        switch (shape) {
        case Label::Plain:
        case Label::Mealy: return !known(a.alphabet, label.read);
        case Label::Stack:
            return !known(a.stackAlphabet, label.top) || !known(a.alphabet, label.read)
                || !std::all_of(label.push.cbegin(), label.push.cend(),
                                [&](const QString &symbol) { return a.stackAlphabet.contains(symbol); });
        case Label::Tape: return !a.stackAlphabet.contains(label.read) || !a.stackAlphabet.contains(label.write);
        }
        return false;
    };
    for (State &state : m_automaton.states)
        for (Transition &transition : state.transitions)
            transition.labels.removeIf(invalid);
}

QStringList AutomatonDocument::parseAlphabet(const QString &text)
{
    QStringList result;
    for (const QString &part : text.split(QLatin1Char(','))) {
        const QString symbol = part.trimmed();
        if (!symbol.isEmpty() && !result.contains(symbol))
            result.append(symbol);
    }
    return result;
}

void AutomatonDocument::setAlphabet(const QStringList &alphabet)
{
    m_automaton.alphabet = alphabet;
    normaliseAlphabets();
    finishChange(Change::Content);
}

void AutomatonDocument::setStackAlphabet(const QStringList &alphabet)
{
    m_automaton.stackAlphabet = alphabet;
    normaliseAlphabets();
    finishChange(Change::Content);
}

void AutomatonDocument::setAllowPartial(bool on)
{
    m_automaton.allowPartial = on;
    finishChange(Change::Content);
}

// --- history ----------------------------------------------------------------------------------------

void AutomatonDocument::finishChange(Change change)
{
    if (change == Change::Content || change == Change::Replaced)
        m_automaton.acceptCache.clear();
    if (change != Change::Input) {
        m_geometry = automatonGeometry(m_automaton);
        m_check = checkAutomaton(m_automaton, m_type);
    }
    remember();
    emit changed(change);
}

void AutomatonDocument::remember()
{
    Automaton copy = m_automaton;
    copy.acceptCache.clear(); // results are not worth an undo step
    const QString json = copy.toJsonString();
    if (m_historyPosition >= 0 && m_history[m_historyPosition] == json)
        return;
    m_history.resize(m_historyPosition + 1);
    m_history.append(json);
    if (m_history.size() > MaxHistory)
        m_history.removeFirst();
    m_historyPosition = m_history.size() - 1;
}

void AutomatonDocument::restore(qsizetype position)
{
    m_historyPosition = position;
    m_automaton = Automaton::fromJsonString(m_history[position]);
    m_geometry = automatonGeometry(m_automaton);
    m_check = checkAutomaton(m_automaton, m_type);
    emit changed(Change::Replaced);
}

void AutomatonDocument::undo()
{
    if (canUndo())
        restore(m_historyPosition - 1);
}

void AutomatonDocument::redo()
{
    if (canRedo())
        restore(m_historyPosition + 1);
}

void AutomatonDocument::replace(Automaton automaton)
{
    // transformations drop the inputs
    if (automaton.simulationInput.isEmpty())
        automaton.simulationInput = m_automaton.simulationInput;
    if (automaton.lastInputs.isEmpty())
        automaton.lastInputs = m_automaton.lastInputs;
    adopt(std::move(automaton));
    finishChange(Change::Replaced);
}

// --- states and transitions -------------------------------------------------------------------------

Transition *AutomatonDocument::transition(const TransitionRef &ref)
{
    return const_cast<Transition *>(findTransition(m_automaton, ref));
}

State &AutomatonDocument::appendState(const std::optional<QPointF> &point)
{
    QList<State> &states = m_automaton.states;
    const auto used = [&states](const QString &name) {
        return std::any_of(states.cbegin(), states.cend(), [&](const State &s) { return s.name == name; });
    };
    State state;
    state.id = m_automaton.maxId() + 1;
    int number = 0;
    do {
        state.name = QStringLiteral("q%1").arg(number++);
    } while (used(state.name));
    if (point) {
        state.x = point->x();
        state.y = point->y();
    } else if (states.isEmpty()) {
        state.x = state.y = 150;
    } else {
        double left = states[0].x, right = left, top = states[0].y, bottom = top;
        for (const State &s : std::as_const(states)) {
            left = std::min(left, s.x);
            right = std::max(right, s.x);
            top = std::min(top, s.y);
            bottom = std::max(bottom, s.y);
        }
        state.x = js::round((left + right) / 2 + 50 + 100 * js::random());
        state.y = js::round((top + bottom) / 2 + 50 + 100 * js::random());
    }
    state.start = states.isEmpty();
    states.append(state);
    return states.last();
}

int AutomatonDocument::addState(const std::optional<QPointF> &point)
{
    const int id = appendState(point).id;
    finishChange(Change::Content);
    return id;
}

int AutomatonDocument::addStateWithTransition(int source, const QPointF &point)
{
    const int id = appendState(point).id;
    appendTransition(source, id);
    finishChange(Change::Content);
    return id;
}

TransitionRef AutomatonDocument::addTransition(int source, int target)
{
    const TransitionRef ref = appendTransition(source, target);
    finishChange(Change::Content);
    return ref;
}

TransitionRef AutomatonDocument::appendTransition(int source, int target)
{
    State *from = m_automaton.stateById(source);
    State *to = m_automaton.stateById(target);
    if (!from || !to)
        return {};
    for (int i = 0; i < from->transitions.size(); ++i)
        if (from->transitions[i].target == target)
            return {source, i};

    Transition transition;
    transition.source = source;
    transition.target = target;
    for (Transition &opposite : to->transitions) {
        if (opposite.target == source && opposite.x + opposite.y == 0) {
            transition.x = opposite.x = ParallelBend;
            break;
        }
    }
    if (source == target)
        transition.y = LoopBend;
    if (const std::optional<Label> label = defaultLabel(*from, true))
        transition.labels.append(*label);
    from->transitions.append(transition);
    return {source, int(from->transitions.size()) - 1};
}

/// The first symbol not used by the state yet.
std::optional<Label> AutomatonDocument::defaultLabel(const State &state, bool needed) const
{
    const QString firstSymbol = m_automaton.alphabet.value(0);
    if (isPushdown(m_type))
        return Label::stack(m_automaton.stackAlphabet.value(0), firstSymbol, {});
    if (m_automaton.alphabet.isEmpty())
        return std::nullopt;
    if (m_type == AutomatonType::TM)
        return Label::tape(firstSymbol, firstSymbol, QStringLiteral("R"));
    const auto create = [this](const QString &symbol) {
        return m_type == AutomatonType::MEALY ? Label::mealy(symbol, QString()) : Label::plain(symbol);
    };
    for (const QString &symbol : m_automaton.alphabet) {
        const bool used = std::any_of(state.transitions.cbegin(), state.transitions.cend(), [&](const Transition &t) {
            return std::any_of(t.labels.cbegin(), t.labels.cend(),
                               [&](const Label &label) { return label.read == symbol; });
        });
        if (!used)
            return create(symbol);
    }
    return needed ? std::optional(create(firstSymbol)) : std::nullopt;
}

void AutomatonDocument::removeState(int id)
{
    State *state = m_automaton.stateById(id);
    if (!state)
        return;
    if (state->start)
        moveStartAwayFrom(*state);
    m_automaton.states.removeIf([id](const State &s) { return s.id == id; });
    for (State &s : m_automaton.states)
        s.transitions.removeIf([id](const Transition &t) { return t.target == id; });
    finishChange(Change::Content);
}

/// Makes the first other state the start state. The only state always stays the start state.
void AutomatonDocument::moveStartAwayFrom(State &state)
{
    for (State &other : m_automaton.states) {
        if (other.id != state.id) {
            other.start = true;
            state.start = false;
            return;
        }
    }
}

void AutomatonDocument::removeTransition(const TransitionRef &ref)
{
    if (!transition(ref))
        return;
    m_automaton.stateById(ref.state)->transitions.removeAt(ref.index);
    finishChange(Change::Content);
}

void AutomatonDocument::renameState(int id, const QString &name)
{
    State *state = m_automaton.stateById(id);
    if (!state)
        return;
    const auto used = [&](const QString &candidate) {
        return std::any_of(m_automaton.states.cbegin(), m_automaton.states.cend(),
                           [&](const State &s) { return s.id != id && s.name == candidate; });
    };
    QString unique = name;
    while (used(unique))
        unique = alternativeName(unique);
    if (state->name == unique)
        return;
    state->name = unique;
    finishChange(Change::Content);
}

void AutomatonDocument::setFinal(int id, bool final)
{
    if (State *state = m_automaton.stateById(id)) {
        state->final = final;
        finishChange(Change::Content);
    }
}

void AutomatonDocument::setStart(int id, bool start)
{
    State *state = m_automaton.stateById(id);
    if (!state)
        return;
    if (start) {
        for (State &other : m_automaton.states)
            other.start = other.id == id;
    } else {
        moveStartAwayFrom(*state);
    }
    finishChange(Change::Content);
}

void AutomatonDocument::setOutput(int id, const QString &output)
{
    if (State *state = m_automaton.stateById(id)) {
        state->output = output;
        normaliseAlphabets();
        finishChange(Change::Content);
    }
}

void AutomatonDocument::moveState(int id, const QPointF &position)
{
    if (State *state = m_automaton.stateById(id)) {
        state->x = position.x();
        state->y = position.y();
        m_geometry = automatonGeometry(m_automaton);
        emit changed(Change::Position);
    }
}

void AutomatonDocument::bendTransition(const TransitionRef &ref, const QPointF &bend)
{
    if (Transition *t = transition(ref)) {
        t->x = bend.x();
        t->y = bend.y();
        m_geometry = automatonGeometry(m_automaton);
        emit changed(Change::Position);
    }
}

void AutomatonDocument::finishMove() { finishChange(Change::Position); }

// --- labels -----------------------------------------------------------------------------------------

void AutomatonDocument::toggleSymbol(const TransitionRef &ref, const QString &symbol)
{
    Transition *t = transition(ref);
    if (!t)
        return;
    const int index = t->indexOfPlain(symbol);
    if (index >= 0) {
        t->labels.removeAt(index);
    } else {
        t->labels.append(Label::plain(symbol));
        sortLabels(t->labels);
    }
    finishChange(Change::Content);
}

void AutomatonDocument::setAllSymbols(const TransitionRef &ref, bool on)
{
    Transition *t = transition(ref);
    if (!t)
        return;
    t->labels.clear();
    if (on) {
        for (const QString &symbol : std::as_const(m_automaton.alphabet))
            t->labels.append(Label::plain(symbol));
        sortLabels(t->labels);
    }
    finishChange(Change::Content);
}

void AutomatonDocument::addDefaultLabel(const TransitionRef &ref)
{
    Transition *t = transition(ref);
    if (!t)
        return;
    if (const std::optional<Label> label = defaultLabel(*m_automaton.stateById(ref.state), t->labels.isEmpty()))
        t->labels.append(*label);
    finishChange(Change::Content);
}

void AutomatonDocument::setLabel(const TransitionRef &ref, int index, const Label &label)
{
    Transition *t = transition(ref);
    if (!t || index >= t->labels.size() || t->labels[index] == label)
        return;
    t->labels[index] = label;
    if (m_type == AutomatonType::MEALY)
        normaliseAlphabets();
    finishChange(Change::Content);
}

void AutomatonDocument::removeLabel(const TransitionRef &ref, int index)
{
    Transition *t = transition(ref);
    if (!t || index < 0 || index >= t->labels.size())
        return;
    t->labels.removeAt(index);
    if (t->labels.isEmpty() && (isPushdown(m_type) || m_type == AutomatonType::TM))
        m_automaton.stateById(ref.state)->transitions.removeAt(ref.index);
    finishChange(Change::Content);
}

QList<int> AutomatonDocument::targets(int source, const QString &symbol) const
{
    QList<int> result;
    if (const State *state = m_automaton.stateById(source))
        for (const Transition &t : state->transitions)
            if (t.hasPlain(symbol) && !result.contains(t.target))
                result.append(t.target);
    return result;
}

void AutomatonDocument::toggleTarget(int source, const QString &symbol, int target)
{
    State *state = m_automaton.stateById(source);
    if (!state || !m_automaton.stateById(target))
        return;
    const QList<int> current = targets(source, symbol);
    const bool remove = current.contains(target);
    for (qsizetype i = state->transitions.size() - 1; i >= 0; --i) {
        Transition &t = state->transitions[i];
        const int index = t.indexOfPlain(symbol);
        if (index < 0 || (remove ? t.target != target : m_type != AutomatonType::DEA))
            continue;
        t.labels.removeAt(index);
        if (t.labels.isEmpty())
            state->transitions.removeAt(i);
    }
    if (!remove) {
        Transition *t = nullptr;
        for (Transition &candidate : state->transitions)
            if (candidate.target == target)
                t = &candidate;
        if (!t) {
            const TransitionRef ref = appendTransition(source, target);
            t = transition(ref);
            t->labels.clear();
        }
        t->labels.append(Label::plain(symbol));
        sortLabels(t->labels);
    }
    finishChange(Change::Content);
}

// --- input ------------------------------------------------------------------------------------------

void AutomatonDocument::setInput(const QStringList &input)
{
    m_automaton.simulationInput = input;
    finishChange(Change::Input);
}

void AutomatonDocument::appendInput(const QString &character)
{
    for (const Qt::CaseSensitivity sensitivity : {Qt::CaseSensitive, Qt::CaseInsensitive}) {
        for (const QString &symbol : std::as_const(m_automaton.alphabet)) {
            if (symbol.compare(character, sensitivity) == 0) {
                setInput(m_automaton.simulationInput + QStringList{symbol});
                return;
            }
        }
    }
}

void AutomatonDocument::rememberInput()
{
    addToLastInputs(m_automaton, m_automaton.simulationInput);
    finishChange(Change::Input);
}

void AutomatonDocument::removeLastInput(int index)
{
    if (index < 0 || index >= m_automaton.lastInputs.size())
        return;
    m_automaton.lastInputs.removeAt(index);
    finishChange(Change::Input);
}

void AutomatonDocument::setAccepted(const QStringList &input, bool accepted)
{
    m_automaton.acceptCache.insert(acceptKey(input), accepted ? 1 : -1);
    emit changed(Change::Input);
}

} // namespace flaci::automata
