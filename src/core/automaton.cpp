#include "automaton.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <ranges>

namespace flaci {

namespace {

// The original files mix numbers and numeric strings ("1" / 1, "true" / true).
double toNumber(const QJsonValue &value, double fallback = 0)
{
    if (value.isDouble())
        return value.toDouble();
    if (value.isString()) {
        bool ok = false;
        const double number = value.toString().trimmed().toDouble(&ok);
        return ok ? number : fallback;
    }
    return fallback;
}

bool toBool(const QJsonValue &value)
{
    return value.isString() ? value.toString() == QLatin1String("true") : value.toBool();
}

QString toText(const QJsonValue &value)
{
    if (value.isDouble())
        return js::number(value.toDouble());
    if (value.isBool())
        return value.toBool() ? QStringLiteral("true") : QStringLiteral("false");
    return value.toString();
}

QStringList toStrings(const QJsonValue &value)
{
    QStringList result;
    const QJsonArray array = value.toArray();
    for (const QJsonValue &entry : array)
        result.append(toText(entry));
    return result;
}

} // namespace

QString typeName(AutomatonType type)
{
    switch (type) {
    case AutomatonType::DEA: return QStringLiteral("DEA");
    case AutomatonType::NEA: return QStringLiteral("NEA");
    case AutomatonType::MEALY: return QStringLiteral("MEALY");
    case AutomatonType::MOORE: return QStringLiteral("MOORE");
    case AutomatonType::DKA: return QStringLiteral("DKA");
    case AutomatonType::NKA: return QStringLiteral("NKA");
    case AutomatonType::TM: return QStringLiteral("TM");
    }
    return QStringLiteral("DEA");
}

AutomatonType typeFromName(const QString &name)
{
    for (AutomatonType type : {AutomatonType::DEA, AutomatonType::NEA, AutomatonType::MEALY,
                               AutomatonType::MOORE, AutomatonType::DKA, AutomatonType::NKA,
                               AutomatonType::TM}) {
        if (typeName(type) == name)
            return type;
    }
    return AutomatonType::DEA;
}

Label Label::plain(const QString &read)
{
    Label label;
    label.read = read;
    return label;
}

Label Label::mealy(const QString &read, const QString &write)
{
    Label label;
    label.shape = Mealy;
    label.read = read;
    label.write = write;
    return label;
}

Label Label::stack(const QString &top, const QString &read, const QStringList &push)
{
    Label label;
    label.shape = Stack;
    label.top = top;
    label.read = read;
    label.push = push;
    return label;
}

Label Label::tape(const QString &read, const QString &write, const QString &move)
{
    Label label;
    label.shape = Tape;
    label.read = read;
    label.write = write;
    label.move = move;
    return label;
}

QJsonValue Label::toJson() const
{
    switch (shape) {
    case Plain: return read;
    case Mealy: return QJsonArray{read, write};
    case Stack: return QJsonArray{top, read, QJsonArray::fromStringList(push)};
    case Tape: return QJsonArray{read, write, move};
    }
    return read;
}

Label Label::fromJson(const QJsonValue &value)
{
    if (!value.isArray())
        return plain(toText(value));
    const QJsonArray parts = value.toArray();
    if (parts.size() < 3)
        return mealy(toText(parts.at(0)), toText(parts.at(1)));
    if (parts.at(2).isArray())
        return stack(toText(parts.at(0)), toText(parts.at(1)), toStrings(parts.at(2)));
    return tape(toText(parts.at(0)), toText(parts.at(1)), toText(parts.at(2)));
}

QString Label::display() const
{
    const auto orEpsilon = [](const QString &symbol) { return symbol.isEmpty() ? QStringLiteral("ε") : symbol; };
    switch (shape) {
    case Plain: return orEpsilon(read);
    case Mealy: return read + QStringLiteral(" / ") + write;
    case Stack:
        return QLatin1Char('(') + orEpsilon(top) + QLatin1Char(',') + orEpsilon(read) + QStringLiteral("):")
            + orEpsilon(push.join(QString()));
    case Tape: return read + QLatin1Char(':') + write + QLatin1Char(',') + move;
    }
    return read;
}

bool Transition::hasPlain(const QString &symbol) const { return indexOfPlain(symbol) >= 0; }

int Transition::indexOfPlain(const QString &symbol) const
{
    for (const auto [i, label] : std::views::enumerate(labels))
        if (label.shape == Label::Plain && label.read == symbol)
            return i;
    return -1;
}

State *Automaton::stateById(int id)
{
    for (State &state : states)
        if (state.id == id)
            return &state;
    return nullptr;
}

const State *Automaton::stateById(int id) const
{
    for (const State &state : states)
        if (state.id == id)
            return &state;
    return nullptr;
}

State *Automaton::startState()
{
    for (State &state : states)
        if (state.start)
            return &state;
    return nullptr;
}

const State *Automaton::startState() const
{
    for (const State &state : states)
        if (state.start)
            return &state;
    return nullptr;
}

int Automaton::maxId() const
{
    int result = 0;
    for (const State &state : states)
        result = std::max(result, state.id);
    return result;
}

QJsonObject Automaton::toJson() const
{
    QJsonArray stateArray;
    for (const State &state : states) {
        QJsonArray transitionArray;
        for (const Transition &transition : state.transitions) {
            QJsonArray labelArray;
            for (const Label &label : transition.labels)
                labelArray.append(label.toJson());
            transitionArray.append(QJsonObject{{QStringLiteral("Source"), transition.source},
                                               {QStringLiteral("Target"), transition.target},
                                               {QStringLiteral("x"), transition.x},
                                               {QStringLiteral("y"), transition.y},
                                               {QStringLiteral("Labels"), labelArray}});
        }
        QJsonObject object{{QStringLiteral("ID"), state.id},
                           {QStringLiteral("Name"), state.name},
                           {QStringLiteral("x"), state.x},
                           {QStringLiteral("y"), state.y},
                           {QStringLiteral("Final"), state.final},
                           {QStringLiteral("Start"), state.start},
                           {QStringLiteral("Radius"), state.radius},
                           {QStringLiteral("Transitions"), transitionArray}};
        if (!state.output.isEmpty())
            object.insert(QStringLiteral("Output"), state.output);
        stateArray.append(object);
    }
    QJsonArray inputs;
    for (const QStringList &input : lastInputs)
        inputs.append(QJsonArray::fromStringList(input));
    QJsonObject cache;
    for (auto it = acceptCache.begin(); it != acceptCache.end(); ++it)
        cache.insert(it.key(), it.value());
    return QJsonObject{{QStringLiteral("Alphabet"), QJsonArray::fromStringList(alphabet)},
                       {QStringLiteral("StackAlphabet"), QJsonArray::fromStringList(stackAlphabet)},
                       {QStringLiteral("States"), stateArray},
                       {QStringLiteral("simulationInput"), QJsonArray::fromStringList(simulationInput)},
                       {QStringLiteral("lastInputs"), inputs},
                       {QStringLiteral("acceptCache"), cache},
                       {QStringLiteral("allowPartial"), allowPartial}};
}

Automaton Automaton::fromJson(const QJsonObject &object)
{
    Automaton automaton;
    automaton.alphabet = toStrings(object.value(QStringLiteral("Alphabet")));
    automaton.stackAlphabet = toStrings(object.value(QStringLiteral("StackAlphabet")));
    automaton.simulationInput = toStrings(object.value(QStringLiteral("simulationInput")));
    automaton.allowPartial = toBool(object.value(QStringLiteral("allowPartial")));
    const QJsonArray inputs = object.value(QStringLiteral("lastInputs")).toArray();
    for (const QJsonValue &input : inputs)
        automaton.lastInputs.append(toStrings(input));
    const QJsonObject cache = object.value(QStringLiteral("acceptCache")).toObject();
    for (auto it = cache.begin(); it != cache.end(); ++it)
        automaton.acceptCache.insert(it.key(), int(toNumber(it.value())));

    const QJsonArray states = object.value(QStringLiteral("States")).toArray();
    for (const QJsonValue &stateValue : states) {
        const QJsonObject source = stateValue.toObject();
        State state;
        state.id = int(toNumber(source.value(QStringLiteral("ID"))));
        state.name = toText(source.value(QStringLiteral("Name")));
        state.x = toNumber(source.value(QStringLiteral("x")));
        state.y = toNumber(source.value(QStringLiteral("y")));
        state.final = toBool(source.value(QStringLiteral("Final")));
        state.start = toBool(source.value(QStringLiteral("Start")));
        state.radius = toNumber(source.value(QStringLiteral("Radius")), 30);
        state.output = toText(source.value(QStringLiteral("Output")));
        const QJsonArray transitions = source.value(QStringLiteral("Transitions")).toArray();
        for (const QJsonValue &transitionValue : transitions) {
            const QJsonObject data = transitionValue.toObject();
            Transition transition;
            transition.source = int(toNumber(data.value(QStringLiteral("Source")), state.id));
            transition.target = int(toNumber(data.value(QStringLiteral("Target"))));
            transition.x = toNumber(data.value(QStringLiteral("x")));
            transition.y = toNumber(data.value(QStringLiteral("y")));
            const QJsonArray labels = data.value(QStringLiteral("Labels")).toArray();
            for (const QJsonValue &label : labels)
                transition.labels.append(Label::fromJson(label));
            state.transitions.append(transition);
        }
        automaton.states.append(state);
    }
    return automaton;
}

QString Automaton::toJsonString() const
{
    return QString::fromUtf8(QJsonDocument(toJson()).toJson(QJsonDocument::Compact));
}

Automaton Automaton::fromJsonString(const QString &text)
{
    return fromJson(QJsonDocument::fromJson(text.toUtf8()).object());
}

} // namespace flaci
