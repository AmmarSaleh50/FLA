#include "regexconvert.h"
#include "ea.h"
#include "lr.h"
#include "resources.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <functional>

namespace flaci {

namespace {

const lr::Tables &tables()
{
    static const lr::Tables instance =
        lr::Tables::fromJson(QJsonDocument::fromJson(readResource(QStringLiteral("tables/regexp.json"))).object());
    return instance;
}

const QList<lr::LexerRule> &lexer()
{
    static const QList<lr::LexerRule> rules{
        {lr::anchored(QStringLiteral(R"(\\[^\\])")), 21},   // escaped character
        {lr::anchored(QStringLiteral(R"(\.)")), 22},
        {lr::anchored(QStringLiteral(R"(-)")), 20},
        {lr::anchored(QStringLiteral(R"(\+)")), 11},
        {lr::anchored(QStringLiteral(R"(\*)")), 10},
        {lr::anchored(QStringLiteral(R"(\|)")), 6},
        {lr::anchored(QStringLiteral(R"(\?)")), 12},
        {lr::anchored(QStringLiteral(R"(\])")), 16},
        {lr::anchored(QStringLiteral(R"(\[)")), 14},
        {lr::anchored(QStringLiteral(R"(\))")), 18},
        {lr::anchored(QStringLiteral(R"(\()")), 17},
        {lr::anchored(QStringLiteral(R"(\{\d+,\d+\})")), 13},
        {lr::anchored(QStringLiteral(R"([^\n])")), 19},
        {lr::anchored(QStringLiteral("$")), 5},
    };
    return rules;
}

QString symbolFor(const QString &character)
{
    return character == QLatin1String(" ") ? QStringLiteral("' '") : character;
}

/// Printable ASCII characters usable as terminals that satisfy the predicate.
QStringList printable(const std::function<bool(char)> &accept)
{
    QStringList result;
    for (char c = 32; c < 127; ++c)
        if (c != '\\' && c != '\'' && c != '|' && accept(c))
            result.append(symbolFor(QString(QLatin1Char(c))));
    return result;
}

bool isDigit(char c) { return c >= '0' && c <= '9'; }
bool isLetter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }

/// Characters matched by \w \W \d \D \s \S; empty for a simple escaped character.
QStringList escapeClass(const QString &name)
{
    if (name == QLatin1String("w")) return printable([](char c) { return isDigit(c) || isLetter(c); }) + QStringList{QStringLiteral("_")};
    if (name == QLatin1String("W")) return printable([](char c) { return !isDigit(c) && !isLetter(c) && c != '_'; });
    if (name == QLatin1String("d")) return printable(isDigit);
    if (name == QLatin1String("D")) return printable([](char c) { return !isDigit(c); });
    if (name == QLatin1String("s"))
        return {QStringLiteral("' '"), QStringLiteral("\\t"), QStringLiteral("\\r"), QStringLiteral("\\n")};
    if (name == QLatin1String("S")) return printable([](char c) { return c != ' '; });
    return {};
}

QString unescape(QString text) { return symbolFor(text.remove(QLatin1Char('\\'))); }

QStringList characterRange(const QString &from, const QString &to)
{
    QStringList result;
    for (int c = from[0].unicode(); c <= to[0].unicode(); ++c)
        result.append(QString(QChar(char16_t(c))));
    return result;
}

std::pair<int, int> repetition(QString text)
{
    const QStringList parts = text.remove(QLatin1Char('{')).remove(QLatin1Char('}')).split(QLatin1Char(','));
    return {parts.value(0).toInt(), parts.value(1).toInt()};
}

// --- automata ------------------------------------------------------------------------------------

class NeaBuilder {
public:
    std::any reduce(int production, lr::Values &v, bool &finished)
    {
        const QString epsilon = QLatin1String("");
        switch (production) {
        case 1: {
            finished = true;
            Automaton a = v.get<Automaton>(1);
            js::sort(a.alphabet);
            return a;
        }
        case 2: {
            Automaton a = fresh();
            insert(a, v.get<Automaton>(1));
            insert(a, v.get<Automaton>(3));
            return a;
        }
        case 4: return single({epsilon});
        case 5: return joined(v.get<Automaton>(1), v.get<Automaton>(2));
        case 8: { // *
            Automaton a = fresh();
            connect(a.states[0], a.states[1], {epsilon});
            connect(a.states[1], a.states[0], {epsilon});
            insert(a, v.get<Automaton>(1));
            return a;
        }
        case 9: { // +
            Automaton a = fresh();
            connect(a.states[1], a.states[0], {epsilon});
            insert(a, v.get<Automaton>(1));
            return a;
        }
        case 10: { // ?
            Automaton a = fresh();
            connect(a.states[0], a.states[1], {epsilon});
            insert(a, v.get<Automaton>(1));
            return a;
        }
        case 11: return repeated(v.get<Automaton>(1), repetition(v.text(2)));
        case 12: return single(v.get<QStringList>(2));
        case 13: return v[2];
        case 14: return single({symbolFor(v.text(1))});
        case 15: return single({v.text(1)});
        case 16: return single(escaped(v.text(1)));
        case 17: return single(printable([](char) { return true; }));
        case 18: return characterRange(v.text(1), v.text(3));
        case 19: return QStringList{symbolFor(v.text(1))};
        case 20:
        case 22: return QStringList{v.text(1)};
        case 21: return escaped(v.text(1));
        case 23: return v.get<QStringList>(1) + v.get<QStringList>(2);
        default: return v[1]; // 3, 6, 7, 24: pass through
        }
    }

private:
    static QStringList escaped(const QString &text)
    {
        const QString name = unescape(text);
        const QStringList characters = escapeClass(name);
        return characters.isEmpty() ? QStringList{name} : characters;
    }

    State state(bool start, bool final)
    {
        State s;
        s.id = m_nextId++;
        s.name = QStringLiteral("q%1").arg(s.id);
        s.start = start;
        s.final = final;
        return s;
    }

    Automaton fresh()
    {
        Automaton a;
        a.stackAlphabet = {QStringLiteral("|")};
        a.states.append(state(true, false));
        a.states.append(state(false, true));
        return a;
    }

    static void connect(State &source, const State &target, const QStringList &symbols)
    {
        Transition transition;
        transition.source = source.id;
        transition.target = target.id;
        for (const QString &symbol : symbols)
            transition.labels.append(Label::plain(symbol));
        source.transitions.append(transition);
    }

    Automaton single(const QStringList &symbols)
    {
        Automaton a = fresh();
        connect(a.states[0], a.states[1], symbols);
        if (symbols != QStringList{QString()})
            a.alphabet = symbols;
        return a;
    }

    static void mergeAlphabet(Automaton &a, const Automaton &other)
    {
        for (const QString &symbol : other.alphabet)
            if (!a.alphabet.contains(symbol))
                a.alphabet.append(symbol);
    }

    /// Places `sub` between the start and the final state of `a` (its first two states).
    static void insert(Automaton &a, const Automaton &sub)
    {
        mergeAlphabet(a, sub);
        for (State s : sub.states) {
            if (s.start) {
                s.start = false;
                connect(a.states[0], s, {QString()});
            }
            if (s.final) {
                s.final = false;
                connect(s, a.states[1], {QString()});
            }
            a.states.append(s);
        }
    }

    static State &finalState(Automaton &a)
    {
        for (State &s : a.states)
            if (s.final)
                return s;
        throw Error(QStringLiteral("Automaton without final state"));
    }

    static Automaton joined(Automaton a, const Automaton &next)
    {
        mergeAlphabet(a, next);
        for (State s : next.states) {
            if (s.start) {
                s.start = false;
                State &end = finalState(a);
                connect(end, s, {QString()});
                end.final = false;
            }
            a.states.append(s);
        }
        return a;
    }

    Automaton renumbered(Automaton a)
    {
        QHash<int, int> ids;
        for (State &s : a.states) {
            ids.insert(s.id, m_nextId);
            s.id = m_nextId++;
            s.name = QStringLiteral("q%1").arg(s.id);
        }
        for (State &s : a.states) {
            for (Transition &transition : s.transitions) {
                transition.source = ids.value(transition.source);
                transition.target = ids.value(transition.target);
            }
        }
        return a;
    }

    Automaton repeated(const Automaton &item, std::pair<int, int> range)
    {
        Automaton a = fresh();
        connect(a.states[0], a.states[1], {QString()});
        for (int i = 0; i < range.first; ++i)
            a = joined(a, renumbered(item));
        const int exit = finalState(a).id;
        for (int i = range.first; i < range.second; ++i) {
            a = joined(a, renumbered(item));
            const State end = finalState(a);
            connect(*a.stateById(exit), end, {QString()});
        }
        return a;
    }

    int m_nextId = 0;
};

// --- grammars ------------------------------------------------------------------------------------

class GrammarBuilder {
public:
    std::any reduce(int production, lr::Values &v, bool &finished)
    {
        const QString bar = QStringLiteral(" | ");
        const QString epsilon = QStringLiteral("EPSILON");
        switch (production) {
        case 1: {
            finished = true;
            QString text = QStringLiteral("N0 -> ") + v.text(1) + QLatin1Char('\n');
            for (const auto &[name, rhs] : std::as_const(m_rules))
                text += name + QStringLiteral(" -> ") + rhs + QLatin1Char('\n');
            return text;
        }
        case 2: return rule(v.text(1) + bar + v.text(3));
        case 4: return epsilon;
        case 5: return v.text(1) + QLatin1Char(' ') + v.text(2);
        case 8: {
            const QString name = newName();
            return rule(name, v.text(1) + bar + v.text(1) + QLatin1Char(' ') + name + bar + epsilon);
        }
        case 9: {
            const QString name = newName();
            return rule(name, v.text(1) + bar + v.text(1) + QLatin1Char(' ') + name);
        }
        case 10: return rule(v.text(1) + bar + epsilon);
        case 11: {
            const auto [from, to] = repetition(v.text(2));
            const QString name = newName();
            QString sequence = (v.text(1) + QLatin1Char(' ')).repeated(from);
            rule(name, sequence.isEmpty() ? epsilon : sequence);
            for (int i = from; i < to; ++i) {
                sequence += v.text(1) + QLatin1Char(' ');
                rule(name, sequence);
            }
            return name;
        }
        case 12: return v.text(2).indexOf(QLatin1Char('|')) > 0 ? rule(v.text(2)) : v.text(2);
        case 13: return v.text(2);
        case 14:
        case 19: return symbolFor(v.text(1));
        case 16:
        case 21: return escaped(v.text(1));
        case 17: return rule(printable([](char) { return true; }).join(QLatin1Char('|')));
        case 18: return characterRange(v.text(1), v.text(3)).join(bar);
        case 23: { // separate statements: the rules are numbered from left to right
            const QString first = classRule(v.text(1));
            const QString second = classRule(v.text(2));
            return first + bar + second;
        }
        case 24: return classRule(v.text(1));
        default: return v[1];
        }
    }

private:
    QString newName() { return QStringLiteral("N%1").arg(++m_counter); }
    QString rule(const QString &name, const QString &rhs)
    {
        m_rules.append({name, rhs});
        return name;
    }
    QString rule(const QString &rhs) { return rule(newName(), rhs); }

    QString classRule(const QString &rhs)
    {
        if (!m_classRules.contains(rhs))
            m_classRules.insert(rhs, rule(rhs));
        return m_classRules.value(rhs);
    }

    QString escaped(const QString &text)
    {
        const QString name = unescape(text);
        const QStringList characters = escapeClass(name);
        if (characters.isEmpty())
            return name;
        if (!m_escapeRules.contains(name))
            m_escapeRules.insert(name, rule(characters.join(QStringLiteral(" | "))));
        return m_escapeRules.value(name);
    }

    QList<std::pair<QString, QString>> m_rules;
    QHash<QString, QString> m_classRules;
    QHash<QString, QString> m_escapeRules;
    int m_counter = 0;
};

template <typename Builder> std::any convert(const QString &expression)
{
    Builder builder;
    return lr::parse(tables(), lexer(), expression, [&builder](int production, lr::Values &values, bool &finished) {
        return builder.reduce(production, values, finished);
    });
}

} // namespace

Automaton regexToNEA(const QString &expression) { return std::any_cast<Automaton>(convert<NeaBuilder>(expression)); }

QString regexToGrammar(const QString &expression)
{
    return std::any_cast<QString>(convert<GrammarBuilder>(expression));
}

bool isRegularExpressionRegular(const QString &expression)
{
    static const QRegularExpression backReference(QStringLiteral("\\\\[0-9]"));
    return !backReference.match(expression).hasMatch();
}

bool areRegexEquivalent(const QString &first, const QString &second)
{
    if (first == second)
        return true;
    const LayoutSuspender suspend;
    const auto canonical = [](const QString &expression) {
        return minimalDEA(neaToDea(regexToNEA(expression)), true).toJson();
    };
    return canonical(first) == canonical(second);
}

} // namespace flaci
