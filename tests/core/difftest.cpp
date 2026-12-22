// Compares the port with recorded results of the original JavaScript.
#include "core/ea.h"
#include "core/grammar.h"
#include "core/regexconvert.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMap>
#include <QSet>
#include <QTextStream>
#include <functional>

using namespace flaci;

namespace {

/// The port has no semantic actions.
QJsonObject withoutActions(QJsonObject grammar)
{
    Grammar rules;
    rules.rules = Grammar::rulesFromJson(grammar.value("bnf").toArray());
    grammar.insert("bnf", rules.rulesToJson());
    return grammar;
}

using Operation = std::function<QJsonValue(const QJsonArray &)>;

/// Reduces automata to the properties both sides define; missing JavaScript values become defaults.
QJsonValue normalise(const QJsonValue &value)
{
    if (value.isObject()) {
        const QJsonObject object = value.toObject();
        if (object.contains(QStringLiteral("States"))) {
            QJsonObject result = Automaton::fromJson(object).toJson();
            for (const QString &key : {QStringLiteral("simulationInput"), QStringLiteral("lastInputs"),
                                       QStringLiteral("acceptCache"), QStringLiteral("allowPartial")})
                result.remove(key);
            if (result.value(QStringLiteral("StackAlphabet")).toArray() == QJsonArray{QStringLiteral("|")})
                result.insert(QStringLiteral("StackAlphabet"), QJsonArray());
            // The original leaves Source = -1 on some merged loops; it always means the owning state.
            QJsonArray states = result.value(QStringLiteral("States")).toArray();
            for (qsizetype i = 0; i < states.size(); ++i) {
                QJsonObject state = states[i].toObject();
                QJsonArray transitions = state.value(QStringLiteral("Transitions")).toArray();
                for (qsizetype k = 0; k < transitions.size(); ++k) {
                    QJsonObject transition = transitions[k].toObject();
                    transition.insert(QStringLiteral("Source"), state.value(QStringLiteral("ID")));
                    transitions[k] = transition;
                }
                state.insert(QStringLiteral("Transitions"), transitions);
                states[i] = state;
            }
            result.insert(QStringLiteral("States"), states);
            return result;
        }
    }
    return value;
}

Automaton automaton(const QJsonArray &args, int index = 0) { return Automaton::fromJson(args.at(index).toObject()); }

Operation onAutomaton(Automaton (*function)(const Automaton &))
{
    return [function](const QJsonArray &args) { return function(automaton(args)).toJson(); };
}

Operation onText(QString (*function)(const QString &))
{
    return [function](const QJsonArray &args) { return function(args.at(0).toString()); };
}

QJsonObject toJson(const Grammar &g)
{
    return {{QStringLiteral("bnf"), g.rulesToJson()},
            {QStringLiteral("terminals"), QJsonArray::fromStringList(g.terminals)},
            {QStringLiteral("nonterminals"), QJsonArray::fromStringList(g.nonterminals)},
            {QStringLiteral("s"), g.start},
            {QStringLiteral("lex"), QJsonObject{{QStringLiteral("rules"), g.lexToJson()}}}};
}

QMap<QString, Operation> operations()
{
    return {
        {"completeDEA", [](const QJsonArray &a) { return completeDEA(automaton(a)).toJson(); }},
        {"minimalDEA", [](const QJsonArray &a) { return minimalDEA(completeDEA(automaton(a))).toJson(); }},
        {"minimalDEACanonical", [](const QJsonArray &a) { return minimalDEA(completeDEA(automaton(a)), true).toJson(); }},
        {"removeEpsilonNEA", onAutomaton(removeEpsilonNEA)},
        {"cleanupNEA", onAutomaton(cleanupNEA)},
        {"neaToDea", onAutomaton(neaToDea)},
        {"removeTrapStates", onAutomaton(removeTrapStates)},
        {"deleteUnusedStates", onAutomaton(deleteUnusedStates)},
        {"combineEA", [](const QJsonArray &a) { return combineEA(automaton(a), automaton(a, 1)).toJson(); }},
        {"build6", [](const QJsonArray &a) { return build6from7tupleKA(automaton(a)).toJson(); }},
        {"eaToGrammar", [](const QJsonArray &a) { return eaToGrammar(automaton(a)); }},
        {"kaToGrammar", [](const QJsonArray &a) { return kaToGrammar(automaton(a)); }},
        {"eaToRegex", [](const QJsonArray &a) { return eaToRegex(automaton(a)); }},
        {"latex", [](const QJsonArray &a) {
             return automatonToLatex(automaton(a), typeFromName(a.at(1).toString()), a.at(2).toString());
         }},
        {"parseBNF", [](const QJsonArray &a) { return toJson(parseBNF(a.at(0).toString())); }},
        {"bnfToText", [](const QJsonArray &a) { return bnfToText(parseBNF(a.at(0).toString())); }},
        {"checkLL1", [](const QJsonArray &a) {
             const LL1Result r = checkLL1(parseBNF(a.at(0).toString()));
             QJsonArray rules;
             for (const LL1Rule &rule : r.rules) {
                 QJsonArray rhs;
                 for (const LL1Alternative &alternative : rule.alternatives)
                     rhs.append(QJsonArray::fromStringList(alternative.first));
                 rules.append(QJsonObject{{"name", rule.name}, {"rhs", rhs},
                                          {"first", QJsonArray::fromStringList(rule.first)},
                                          {"follow", QJsonArray::fromStringList(rule.follow)},
                                          {"F1", rule.f1}, {"F2", rule.f2}});
             }
             return QJsonObject{{"F1", r.f1}, {"F2", r.f2}, {"bnf", rules}};
         }},
        {"cleanupGrammar", onText(cleanupGrammar)},
        {"removeChainsGrammar", onText(removeChainsGrammar)},
        {"removeEpsilonGrammar", onText(removeEpsilonGrammar)},
        {"insertEpsilonGrammar", onText(insertEpsilonGrammar)},
        {"convertGrammarToCNF", onText(convertGrammarToCNF)},
        {"removeLeftRecursionGrammar", onText(removeLeftRecursionGrammar)},
        {"leftFactorGrammar", onText(leftFactorGrammar)},
        {"isGrammarRegular", [](const QJsonArray &a) {
             const RegularResult r = isGrammarRegular(a.at(0).toString());
             if (!r.regular)
                 return QJsonObject{{"result", "FAILED"}, {"reason", r.failedProduction}};
             return QJsonObject{{"result", "OK"}, {r.left ? "left" : "right", true}};
         }},
        {"leftToRight", onText(leftRegularToRightRegular)},
        {"regularToNEA", [](const QJsonArray &a) { return regularGrammarToNEA(a.at(0).toString()).toJson(); }},
        {"cfgToNKA", [](const QJsonArray &a) { return contextFreeGrammarToNKA(a.at(0).toString()).toJson(); }},
        {"regexToNEA", [](const QJsonArray &a) { return regexToNEA(a.at(0).toString()).toJson(); }},
        {"regexToGrammar", onText(regexToGrammar)},
    };
}

QString print(const QJsonValue &value)
{
    if (value.isString())
        return value.toString();
    return QString::fromUtf8(QJsonDocument(QJsonArray{value}).toJson(QJsonDocument::Compact));
}

/// checkLL1 of the original repeats the symbols of every alternative; only the sets are compared.
QJsonValue reduceLL1(const QJsonObject &source)
{
    QJsonArray rules;
    for (const QJsonValue &value : source.value("bnf").toArray()) {
        QJsonObject rule = value.toObject();
        QJsonArray rhs;
        for (const QJsonValue &alternative : rule.value("rhs").toArray())
            rhs.append(alternative.toArray().at(2));
        rule.insert("rhs", rhs);
        rules.append(rule);
    }
    return QJsonObject{{"F1", source.value("F1")}, {"F2", source.value("F2")}, {"bnf", rules}};
}

/// Compares two DEAs by exploring their product; a missing transition leads to a dead state (0).
bool sameLanguage(const Automaton &a, const Automaton &b)
{
    const auto startOf = [](const Automaton &x) {
        for (const State &s : x.states)
            if (s.start)
                return s.id;
        return 0;
    };
    const auto next = [](const Automaton &x, int id, const QString &symbol) {
        if (const State *s = id ? x.stateById(id) : nullptr)
            for (const Transition &t : s->transitions)
                for (const Label &l : t.labels)
                    if (l.read == symbol)
                        return t.target;
        return 0;
    };
    const auto accepts = [](const Automaton &x, int id) {
        const State *s = id ? x.stateById(id) : nullptr;
        return s && s->final;
    };
    QStringList alphabet = a.alphabet + b.alphabet;
    alphabet.removeDuplicates();
    QList<std::pair<int, int>> queue{{startOf(a), startOf(b)}};
    QSet<std::pair<int, int>> seen{queue[0]};
    while (!queue.isEmpty()) {
        const auto [p, q] = queue.takeFirst();
        if (accepts(a, p) != accepts(b, q))
            return false;
        for (const QString &symbol : std::as_const(alphabet)) {
            const std::pair<int, int> target{next(a, p, symbol), next(b, q, symbol)};
            if (!seen.contains(target)) {
                seen.insert(target);
                queue.append(target);
            }
        }
    }
    return true;
}

/// Empty expressions stand for the language of the empty word.
bool describesLanguage(const QString &expression, const Automaton &source)
{
    Automaton nea;
    if (expression.isEmpty()) {
        State s;
        s.id = 1;
        s.start = s.final = true;
        nea.states.append(s);
    } else {
        nea = regexToNEA(expression);
    }
    return sameLanguage(neaToDea(nea), neaToDea(source));
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    QTextStream out(stdout);
    QFile file(application.arguments().value(1));
    const int shown = application.arguments().value(2, QStringLiteral("2")).toInt();
    if (!file.open(QIODevice::ReadOnly)) {
        out << "cannot read fixtures\n";
        return 2;
    }
    const LayoutSuspender suspend;
    const auto table = operations();
    QMap<QString, int> passed, failed, errors;
    int languageOk = 0;
    int languageWrong = 0;
    for (const QJsonValue &value : QJsonDocument::fromJson(file.readAll()).array()) {
        const QJsonObject test = value.toObject();
        const QString op = test.value("op").toString();
        QJsonValue expected = test.value("result");
        const bool expectError = expected.toObject().contains(QStringLiteral("error"));
        QJsonValue actual;
        QString error;
        try {
            actual = table.value(op)(test.value("args").toArray());
        } catch (const Error &e) {
            error = e.text;
        }
        const QJsonValue result = actual;
        bool ok;
        if (expectError || !error.isEmpty()) {
            ok = expectError && !error.isEmpty();
            ++errors[op];
            // syntax errors are shown to the user and have to be identical
            const QString message = expected.toObject().value("error").toString();
            if (ok && message.contains(QLatin1String(" error on line")))
                ok = message == error;
            actual = error.isEmpty() ? result : QJsonValue(error);
        } else {
            if (op == QLatin1String("checkLL1"))
                expected = reduceLL1(expected.toObject());
            else if (op == QLatin1String("parseBNF"))
                expected = withoutActions(expected.toObject());
            ok = normalise(expected) == normalise(actual);
        }
        if (op == QLatin1String("eaToRegex") && error.isEmpty()) {
            // The original crashes on some automata, so correctness is checked on the language itself.
            const bool crashed = expectError
                && expected.toObject().value("error").toString().startsWith(QLatin1String("Cannot read properties"));
            const bool correct = describesLanguage(actual.toString(), automaton(test.value("args").toArray()));
            ok = correct && (ok || crashed);
            ++(correct ? languageOk : languageWrong);
        }
        ++(ok ? passed : failed)[op];
        if (!ok && failed[op] <= shown)
            out << "FAILED " << op << "\n  input    " << print(test.value("args")) << "\n  expected "
                << print(expected) << "\n  actual   " << print(actual) << "\n";
    }
    out << "eaToRegex language check: " << languageOk << " correct, " << languageWrong << " wrong\n";
    int total = 0;
    for (const QString &op : table.keys()) {
        out << QStringLiteral("%1 %2 passed, %3 failed, %4 errors\n")
                   .arg(op, -28).arg(passed[op], 4).arg(failed[op], 3).arg(errors[op], 3);
        total += failed[op];
    }
    return total == 0 ? 0 : 1;
}
