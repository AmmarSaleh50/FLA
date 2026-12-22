#include "lr.h"

#include <QJsonArray>
#include <ranges>

namespace flaci::lr {

namespace {

constexpr int EndSymbol = 1;

/// Mirrors the "Jison generated lexer" including its error positions.
class Lexer {
public:
    Lexer(const QList<LexerRule> &rules, const QString &input) : m_rules(rules), m_input(input) {}

    int next()
    {
        while (true) {
            if (m_done)
                return EndSymbol;
            if (m_position >= m_input.size())
                m_done = true;
            int token = -1;
            const char16_t first = m_position < m_input.size() ? m_input[m_position].unicode() : u'\uffff';
            for (const auto [i, candidate] : std::views::enumerate(m_rules)) {
                if (first < 128 && !candidate.rule.first()[first])
                    continue;
                const auto end = candidate.rule.match(m_input, m_position);
                if (!end || (*end == m_position && i != m_rules.size() - 1))
                    continue;
                text = m_input.mid(m_position, *end - m_position);
                line += int(text.count(QLatin1Char('\n')));
                m_position = *end;
                token = candidate.token;
                break;
            }
            if (token > 0)
                return token;
            if (token < 0) {
                if (m_position >= m_input.size())
                    return EndSymbol;
                text.clear();
                throw Error(QStringLiteral("Lexical error on line %1. Unrecognized text.\n%2")
                                .arg(line + 1).arg(showPosition()));
            }
        }
    }

    QString showPosition() const
    {
        const QString past = m_input.left(m_position - text.size());
        QString before = (past.size() > 20 ? QStringLiteral("...") : QString()) + past.right(20).remove(QLatin1Char('\n'));
        QString upcoming = text;
        if (upcoming.size() < 20)
            upcoming += m_input.mid(m_position, 20 - upcoming.size());
        const QString shown = (upcoming.left(20) + (upcoming.size() > 20 ? QStringLiteral("...") : QString()))
                                  .remove(QLatin1Char('\n'));
        return before + shown + QLatin1Char('\n') + QString(before.size(), QLatin1Char('-')) + QLatin1Char('^');
    }

    QString text;
    int line = 0;

private:
    const QList<LexerRule> &m_rules;
    QString m_input;
    qsizetype m_position = 0;
    bool m_done = false;
};

} // namespace

Tables Tables::fromJson(const QJsonObject &object)
{
    Tables result;
    const QJsonObject symbols = object.value(QStringLiteral("symbols_")).toObject();
    for (auto it = symbols.begin(); it != symbols.end(); ++it)
        result.symbols.insert(it.key(), it.value().toInt());
    const QJsonObject terminals = object.value(QStringLiteral("terminals_")).toObject();
    for (auto it = terminals.begin(); it != terminals.end(); ++it)
        result.terminals.insert(it.key().toInt(), it.value().toString());
    const QJsonArray productions = object.value(QStringLiteral("productions_")).toArray();
    for (const QJsonValue &production : productions) {
        const QJsonArray pair = production.toArray();
        result.productions.append({pair.at(0).toInt(), pair.at(1).toInt()});
    }
    int width = 0;
    for (const int symbol : std::as_const(result.symbols))
        width = std::max(width, symbol + 1);
    const QJsonArray table = object.value(QStringLiteral("table")).toArray();
    result.actions = Grid<Action>(int(table.size()), width);
    for (int state = 0; state < result.actions.rows(); ++state) {
        const QJsonObject source = table[state].toObject();
        for (auto it = source.begin(); it != source.end(); ++it) {
            Action action;
            if (it.value().isArray()) {
                const QJsonArray entry = it.value().toArray();
                action = {Action::Type(entry.at(0).toInt()), entry.at(1).toInt()};
            } else {
                action = {Action::Goto, it.value().toInt()};
            }
            result.actions[state, it.key().toInt()] = action;
        }
    }
    return result;
}

std::any parse(const Tables &tables, const QList<LexerRule> &rules, const QString &input, const Reducer &reducer)
{
    Lexer lexer(rules, input);
    QList<int> states{0};
    QList<std::any> values;

    int line = 0; // line of the last shifted token, as reported by Jison
    int symbol = lexer.next();
    while (true) {
        const Action action = tables.actions[states.last(), symbol];
        switch (action.type) {
        case Action::Shift:
            values.append(lexer.text);
            states.append(action.target);
            line = lexer.line;
            symbol = lexer.next();
            break;
        case Action::Reduce: {
            const auto [lhs, length] = tables.productions.at(action.target);
            bool finished = false;
            Values view(values, length);
            std::any value = reducer(action.target, view, finished);
            if (finished)
                return value;
            values.remove(values.size() - length, length);
            states.remove(states.size() - length, length);
            values.append(std::move(value));
            states.append(tables.actions[states.last(), lhs].target);
            break;
        }
        case Action::Accept:
            return values.isEmpty() ? std::any() : values.last();
        default: {
            QStringList expected;
            for (int other = 3; other < tables.actions.columns(); ++other)
                if (tables.actions[states.last(), other].type != Action::None && tables.terminals.contains(other))
                    expected.append(QLatin1Char('\'') + tables.terminals.value(other) + QLatin1Char('\''));
            throw Error(QStringLiteral("Parse error on line %1:\n%2\nExpecting %3")
                            .arg(line + 1)
                            .arg(lexer.showPosition(), expected.join(QStringLiteral(", "))));
        }
        }
    }
}

} // namespace flaci::lr
