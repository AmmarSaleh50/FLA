// Replays the results recorded from the original JavaScript (generate_fixtures.js) with the C++ code.
#include "core/i18n.h"
#include "modules/automata/atocc.h"
#include "modules/automata/automatondocument.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <cmath>
#include <cstdio>

using namespace flaci;
using namespace flaci::automata;

namespace {

const QString Separator = QStringLiteral("°");

QString toText(const QJsonValue &value)
{
    return QString::fromUtf8(QJsonDocument(QJsonArray{value}).toJson(QJsonDocument::Compact));
}

QString messageKey(const Message &message)
{
    if (message.parameters.isEmpty())
        return message.key;
    QJsonObject parameters;
    for (auto it = message.parameters.cbegin(); it != message.parameters.cend(); ++it)
        parameters.insert(it.key(), it.value());
    return message.key + QLatin1Char(' ')
        + QString::fromUtf8(QJsonDocument(parameters).toJson(QJsonDocument::Compact));
}
/// The original writes numbers and strings in any order.
QString comparableMessage(const QString &message)
{
    const qsizetype brace = message.indexOf(QLatin1Char('{'));
    if (brace < 0)
        return message;
    QJsonObject object = QJsonDocument::fromJson(message.mid(brace).toUtf8()).object();
    for (auto it = object.begin(); it != object.end(); ++it)
        it.value() = it.value().toVariant().toString();
    return message.left(brace) + toText(object);
}

/// Content of an automaton without the known results, which this program manages differently.
QString comparable(const QJsonObject &object)
{
    Automaton automaton = Automaton::fromJson(object);
    automaton.acceptCache.clear();
    return automaton.toJsonString();
}

QString checkCase(const QJsonObject &fixture, AutomatonType type)
{
    const CheckResult check = checkAutomaton(Automaton::fromJson(fixture["automaton"].toObject()), type);
    const QJsonObject expected = fixture["result"].toObject();
    if (check.correct != expected["correct"].toBool())
        return QStringLiteral("correct differs, message %1").arg(check.message.key);
    if (comparableMessage(messageKey(check.message)) != comparableMessage(expected["message"].toString()))
        return messageKey(check.message);
    QJsonArray states;
    for (const StateCheck &state : check.states) {
        QJsonArray transitions;
        for (const TransitionCheck &transition : state.transitions) {
            QJsonArray labels;
            for (int label : transition.labels)
                labels.append(label);
            transitions.append(QJsonObject{{"error", transition.error}, {"labels", labels}});
        }
        states.append(QJsonObject{{"error", state.error}, {"transitions", transitions}});
    }
    return states == expected["states"].toArray() ? QString() : toText(states);
}

QString geometryCase(const QJsonObject &fixture)
{
    const Automaton automaton = Automaton::fromJson(fixture["automaton"].toObject());
    const AutomatonGeometry geometry = automatonGeometry(automaton);
    const QJsonArray states = fixture["result"].toArray();
    const auto differs = [](const QPointF &point, const QJsonValue &expected) {
        constexpr double Tolerance = 0.02;
        return std::abs(point.x() - expected.toObject()["x"].toDouble()) > Tolerance
            || std::abs(point.y() - expected.toObject()["y"].toDouble()) > Tolerance;
    };
    for (qsizetype s = 0; s < geometry.size(); ++s) {
        for (qsizetype t = 0; t < geometry[s].size(); ++t) {
            const TransitionGeometry &actual = geometry[s][t];
            const QJsonObject expected = states[s][t].toObject();
            const QString place = QStringLiteral("state %1 transition %2: ").arg(s).arg(t);
            for (int i = 0; i < 2; ++i)
                if (differs(actual.control[i], expected["path"].toArray()[i]))
                    return place + QStringLiteral("control point");
            for (int i = 0; i < 8; ++i)
                if (differs(actual.arrow[i], expected["arrow"].toArray()[i]))
                    return place + QStringLiteral("arrow %1: %2 %3").arg(i).arg(actual.arrow[i].x()).arg(actual.arrow[i].y())
                        + toText(expected["arrow"].toArray()[i]);
            if (differs(actual.text, expected["text"]))
                return place + QStringLiteral("text");
            const QString horizontal = actual.textAlign & Qt::AlignLeft ? QStringLiteral("left")
                : actual.textAlign & Qt::AlignRight                     ? QStringLiteral("right")
                                                                        : QStringLiteral("center");
            const QString vertical = actual.textAlign & Qt::AlignTop ? QStringLiteral("top")
                : actual.textAlign & Qt::AlignBottom                 ? QStringLiteral("bottom")
                                                                     : QStringLiteral("center");
            if (horizontal != expected["align"].toString() || vertical != expected["valign"].toString())
                return place + horizontal + QLatin1Char(' ') + vertical;
        }
    }
    return {};
}

QStringList lines(const Trace &trace)
{
    QStringList result;
    for (const Configuration &c : trace.items)
        result.append(QStringLiteral("%1|%2|%3|%4|%5|%6|%7|%8")
                          .arg(QString::number(c.state), c.input.join(Separator), c.stack.join(Separator),
                               c.output.join(Separator), QString::number(c.pointer), QString::number(c.lastPointer),
                               QString::number(c.transition), QString::number(c.label)));
    return result;
}
qsizetype count(const QJsonValue &items) { return items.isArray() ? items.toArray().size() : items.toObject()["count"].toInt(); }
bool matches(const QStringList &actual, const QJsonValue &expected)
{
    if (expected.isArray())
        return QJsonArray::fromStringList(actual) == expected.toArray();
    return actual.size() == expected.toObject()["count"].toInt()
        && QString::fromLatin1(QCryptographicHash::hash(actual.join(QLatin1Char('\n')).toUtf8(),
                                                        QCryptographicHash::Md5).toHex()) == expected.toObject()["md5"].toString();
}

/// The original stops a DKA at the end of the input as soon as a state is reached again, and fails with a
/// stack overflow in endless epsilon loops. Here the run goes on up to a limit, so it must be a continuation.
bool isKnownContinuation(const SimulationResult &result, const QJsonObject &expected)
{
    if (expected.contains("error"))
        return expected["error"].toString() == QLatin1String("overflow") && !result.message.isEmpty();
    const QJsonValue items = expected["traces"].toArray()[0].toObject()["items"];
    const qsizetype size = count(items);
    const Trace &trace = result.traces.first();
    if (trace.items.size() <= size || !trace.items[size - 1].input.isEmpty())
        return false;
    Trace start = trace;
    start.items.resize(size);
    start.items.last().transition = -1;
    start.items.last().label = -1;
    return matches(lines(start), items);
}

int continuations = 0;

QString simulationCase(const QJsonObject &fixture, AutomatonType type)
{
    const Automaton automaton = Automaton::fromJson(fixture["automaton"].toObject());
    const QStringList input = fixture["input"].toVariant().toStringList();
    const QJsonObject expected = fixture["result"].toObject();
    const bool correct = checkAutomaton(automaton, type).correct;
    if (!correct || !expected["correct"].toBool(true))
        return correct == expected["correct"].toBool(true) ? QString() : QStringLiteral("correct differs");
    const SimulationResult result = simulate(automaton, type, input);

    if (type == AutomatonType::DKA) { // independent of the original: the nondeterministic run must agree
        const SimulationResult other = simulate(automaton, AutomatonType::NKA, input);
        if (result.message.isEmpty() && other.message.isEmpty() && result.accepted() != other.accepted())
            return QStringLiteral("DKA and NKA disagree");
        if (isKnownContinuation(result, expected)) {
            ++continuations;
            return {};
        }
    }
    const QJsonArray traces = expected["traces"].toArray();
    if (traces.size() != result.traces.size())
        return QStringLiteral("%1 traces instead of %2").arg(result.traces.size()).arg(traces.size());
    for (qsizetype i = 0; i < traces.size(); ++i) {
        const QStringList actual = lines(result.traces[i]);
        if (!matches(actual, traces[i].toObject()["items"]) || result.traces[i].accept != traces[i].toObject()["accept"].toBool())
            return QStringLiteral("trace %1: accept %2\n%3").arg(i).arg(result.traces[i].accept).arg(actual.join(QLatin1Char('\n')));
    }
    const QString message = expected["messages"].toArray().first().toString();
    return comparableMessage(messageKey(result.message)) == comparableMessage(message) ? QString() : messageKey(result.message);
}

QString editCase(const QJsonObject &fixture, AutomatonType type)
{
    AutomatonDocument document(QString::fromUtf8(QJsonDocument(fixture["automaton"].toObject()).toJson()), type);
    const bool plain = isFinite(type) || type == AutomatonType::MOORE;
    const QJsonArray steps = fixture["steps"].toArray();
    for (const QJsonValue &step : steps) {
        const QString op = step[0].toString();
        const int id = step[1].toInt();
        const State *state = document.automaton().stateById(id);
        const TransitionRef ref{id, step[2].toInt()};
        const Transition *transition = state ? findTransition(document.automaton(), ref) : nullptr;
        if (op == "undo")
            document.undo();
        else if (op == "redo")
            document.redo();
        else if (op == "addState")
            document.addState(QPointF(id, step[2].toInt()));
        else if (!state)
            continue;
        else if (op == "addTransition") {
            if (document.automaton().stateById(step[2].toInt()))
                document.addTransition(id, step[2].toInt());
        } else if (op == "removeState") {
            if (document.automaton().states.size() > 1)
                document.removeState(id);
        } else if (op == "rename")
            document.renameState(id, step[2].toString());
        else if (op == "start")
            document.setStart(id, true);
        else if (!transition)
            continue;
        else if (op == "removeTransition")
            document.removeTransition(ref);
        else if (op == "toggle" && plain)
            document.toggleSymbol(ref, step[3].toString());
        else if (op == "addLabel" && !plain)
            document.addDefaultLabel(ref);
        else if (op == "removeLabel" && !plain && step[3].toInt() < transition->labels.size())
            document.removeLabel(ref, step[3].toInt());
    }
    const QJsonObject expected = fixture["result"].toObject();
    if (document.canUndo() != expected["canUndo"].toBool() || document.canRedo() != expected["canRedo"].toBool())
        return QStringLiteral("undo or redo availability");
    const QString actual = comparable(document.automaton().toJson());
    return actual == comparable(expected) ? QString() : actual;
}

QString loadCase(const QJsonObject &fixture, AutomatonType type)
{
    const AutomatonDocument document(QString::fromUtf8(QJsonDocument(fixture["automaton"].toObject()).toJson()), type);
    const QString actual = comparable(document.automaton().toJson());
    return actual == comparable(fixture["result"].toObject()) ? QString() : actual;
}

QString xmlCase(const QJsonObject &fixture)
{
    const QJsonObject expected = fixture["result"].toObject();
    const QByteArray data = fixture["xml"].toString().toUtf8();
    if (!isAtoccFile(data))
        return QStringLiteral("not recognised");
    try {
        const AtoccAutomaton imported = parseAtocc(data);
        if (typeName(imported.type) != expected["type"].toString())
            return typeName(imported.type);
        const QString actual = comparable(imported.automaton.toJson());
        return actual == comparable(expected["automaton"].toObject()) ? QString() : actual;
    } catch (const Error &error) {
        return error.text == T(expected["error"].toString()) ? QString() : error.text;
    }
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QFile file(app.arguments().value(1));
    if (!file.open(QIODevice::ReadOnly)) {
        std::puts("usage: flaci_automata_difftest <automata.json>");
        return 2;
    }
    const QJsonArray fixtures = QJsonDocument::fromJson(file.readAll()).array();
    QMap<QString, std::pair<int, int>> statistics; // cases, failures
    int failures = 0;
    for (const QJsonValue &value : fixtures) {
        const QJsonObject fixture = value.toObject();
        const QString op = fixture["op"].toString();
        const AutomatonType type = typeFromName(fixture["type"].toString());
        QString difference;
        try {
            difference = op == "check"  ? checkCase(fixture, type)
                : op == "geometry"      ? geometryCase(fixture)
                : op == "simulate"      ? simulationCase(fixture, type)
                : op == "edit"          ? editCase(fixture, type)
                : op == "load"          ? loadCase(fixture, type)
                : op == "xml"           ? xmlCase(fixture)
                                        : QStringLiteral("unknown operation");
        } catch (const Error &error) {
            difference = QStringLiteral("exception: ") + error.text;
        }
        auto &[cases, failed] = statistics[op + QLatin1Char(' ') + fixture["type"].toString()];
        ++cases;
        if (difference.isEmpty())
            continue;
        ++failed;
        if (++failures <= 10)
            std::printf("FAILED %s\n  got: %s\n\n", qPrintable(toText(fixture)), qPrintable(difference));
    }
    for (auto it = statistics.cbegin(); it != statistics.cend(); ++it)
        std::printf("%-16s %4d cases, %d failed\n", qPrintable(it.key()), it->first, it->second);
    std::printf("%lld cases, %d failed; %d DKA runs continue where the original stops\n", (long long)fixtures.size(),
                failures, continuations);
    return failures == 0 && !fixtures.isEmpty() ? 0 : 1;
}
