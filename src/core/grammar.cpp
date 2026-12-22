#include "grammar.h"
#include "lr.h"
#include "resources.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSet>
#include <cmath>

namespace flaci {

namespace {

constexpr QChar NoBreakSpace(0x00A0);

// Semantic types used while parsing the text notation
using Symbols = QList<Symbol>;
using Alternatives = QList<Alternative>;
using Rules = QList<Rule>;

bool containsQuoted(const QString &text)
{
    static const QRegularExpression quoted(QStringLiteral("\"[^\"]+\"|'[^']+'"));
    return quoted.match(text).hasMatch();
}

/// 'a b' -> a·b (non breaking space); nothing for unquoted identifiers
std::optional<QString> unquote(const QString &text)
{
    if (!containsQuoted(text))
        return std::nullopt;
    QString inner = text.mid(1, text.size() - 2);
    return inner.replace(QLatin1Char(' '), NoBreakSpace);
}

bool isNumeric(const QString &text)
{
    bool ok = false;
    text.trimmed().toDouble(&ok);
    return ok && !text.contains(QLatin1Char('n'), Qt::CaseInsensitive);
}

int leadingInt(const QString &text)
{
    static const QRegularExpression number(QStringLiteral("^\\s*([+-]?\\d+)"));
    return number.match(text).captured(1).toInt();
}

/// Expands "a ... z" and "1 ... 20" to one alternative per element.
Alternatives expandRange(const QString &from, const QString &to)
{
    const QString first = unquote(from).value_or(from);
    const QString last = unquote(to).value_or(to);
    Alternatives result;
    const auto add = [&result](const QString &name) { result.append({{Symbol{name, false}}, QString()}); };
    if (isNumeric(first) && isNumeric(last)) {
        for (int i = leadingInt(first); i <= leadingInt(last); ++i)
            add(QString::number(i));
        return result;
    }
    if (first.size() != 1 || last.size() != 1)
        throw Error(QStringLiteral("Invalid range: %1 ... %2").arg(from, to));
    for (int c = first[0].unicode(); c <= last[0].unicode(); ++c)
        add(QString(QChar(char16_t(c))));
    return result;
}

const lr::Tables &bnfTables()
{
    static const lr::Tables tables =
        lr::Tables::fromJson(QJsonDocument::fromJson(readResource(QStringLiteral("tables/bnf.json"))).object());
    return tables;
}

const QList<lr::LexerRule> &bnfLexer()
{
    static const QList<lr::LexerRule> rules{
        {"EPSILON", 16},
        {"\\.\\.\\.", 12},
        {"\\n", 17},
        {"\\|", 14},
        {"->", 8},
        {"('[^'\\n]+')|([^\\s|]+)", 7},
        {"\\s", 0},
        {"$", 5},
    };
    return rules;
}

/// first + rest; the rules of the notation are right recursive, so copying `rest` every time would take long
template <typename T>
QList<T> prepended(const QList<T> &first, QList<T> rest)
{
    for (qsizetype i = first.size() - 1; i >= 0; --i)
        rest.prepend(first[i]);
    return rest;
}

Rules parseRules(const QString &text)
{
    const auto reduce = [](int production, lr::Values &v, bool &finished) -> std::any {
        switch (production) {
        case 1: finished = true; return v.take<Rules>(1);
        case 2: finished = true; return Rules();
        case 3: return Rules{v.get<Rule>(1)};
        case 4: return prepended(Rules{v.take<Rule>(1)}, v.take<Rules>(2));
        case 5: return Rule{v.text(1).trimmed(), v.take<Alternatives>(3)};
        case 6: return Alternatives{{v.take<Symbols>(1), QString()}};
        case 7: return expandRange(v.text(1), v.text(3));
        case 8: return prepended(Alternatives{{v.take<Symbols>(1), QString()}}, v.take<Alternatives>(5));
        case 9: return prepended(expandRange(v.text(1), v.text(3)), v.take<Alternatives>(7));
        case 10: return v.take<Symbols>(1);
        case 11: return prepended(v.take<Symbols>(1), v.take<Symbols>(2));
        case 12: return Symbols();
        case 13: {
            const QString token = v.text(1);
            if (const auto inner = unquote(token)) {
                QString name = inner->trimmed();
                if (name.isEmpty())
                    name = NoBreakSpace;
                // Quoted names are terminals, even if a rule of that name exists.
                return Symbols{Symbol{QLatin1Char('\'') + name, false}};
            }
            return Symbols{Symbol{token.trimmed(), true}};
        }
        default: return QString(); // newlines
        }
    };
    Rules rules = std::any_cast<Rules>(lr::parse(bnfTables(), bnfLexer(), text, reduce));
    QSet<QString> names;
    for (const Rule &rule : std::as_const(rules))
        names.insert(rule.name);
    for (Rule &rule : rules) {
        for (Alternative &alternative : rule.alternatives) {
            for (Symbol &symbol : alternative.symbols) {
                if (symbol.nonterminal)
                    symbol.nonterminal = names.contains(symbol.name);
                else if (symbol.name.size() > 1 && symbol.name.startsWith(QLatin1Char('\'')))
                    symbol.name.remove(0, 1);
            }
        }
    }
    return rules;
}

QString escapeQuotes(QString text) { return text.replace(QLatin1Char('"'), QStringLiteral("\\\"")); }

} // namespace

QJsonArray Grammar::rulesToJson() const
{
    QJsonArray result;
    for (const Rule &rule : rules) {
        QJsonArray rhs;
        for (const Alternative &alternative : rule.alternatives) {
            QJsonArray symbols;
            for (const Symbol &symbol : alternative.symbols)
                symbols.append(QJsonObject{{QStringLiteral("name"), symbol.name},
                                           {QStringLiteral("type"), symbol.nonterminal ? QStringLiteral("nt")
                                                                                       : QStringLiteral("t")}});
            rhs.append(QJsonArray{symbols, alternative.action});
        }
        result.append(QJsonObject{{QStringLiteral("name"), rule.name}, {QStringLiteral("rhs"), rhs}});
    }
    return result;
}

QJsonArray Grammar::lexToJson() const
{
    QJsonArray result;
    for (const LexRule &rule : lex)
        result.append(QJsonObject{{QStringLiteral("expression"), rule.expression},
                                  {QStringLiteral("name"), rule.name}});
    return result;
}

QList<Rule> Grammar::rulesFromJson(const QJsonArray &array)
{
    QList<Rule> result;
    for (const QJsonValue &ruleValue : array) {
        const QJsonObject source = ruleValue.toObject();
        Rule rule;
        rule.name = source.value(QStringLiteral("name")).toString();
        const QJsonArray rhs = source.value(QStringLiteral("rhs")).toArray();
        for (const QJsonValue &alternativeValue : rhs) {
            const QJsonArray pair = alternativeValue.toArray();
            Alternative alternative;
            alternative.action = pair.at(1).toString();
            const QJsonArray symbols = pair.at(0).toArray();
            for (const QJsonValue &symbolValue : symbols) {
                const QJsonObject symbol = symbolValue.toObject();
                alternative.symbols.append({symbol.value(QStringLiteral("name")).toString(),
                                            symbol.value(QStringLiteral("type")).toString() == QLatin1String("nt")});
            }
            rule.alternatives.append(alternative);
        }
        result.append(rule);
    }
    return result;
}

QList<LexRule> Grammar::lexFromJson(const QJsonArray &array)
{
    QList<LexRule> result;
    for (const QJsonValue &value : array) {
        const QJsonObject rule = value.toObject();
        result.append({rule.value(QStringLiteral("expression")).toString(),
                       rule.value(QStringLiteral("name")).toString()});
    }
    return result;
}

Grammar parseBNF(const QString &text)
{
    Grammar grammar;
    grammar.rules = parseRules(text);

    // merge rules with the same left hand side
    for (int i = 0; i < grammar.rules.size(); ++i) {
        for (int z = i + 1; z < grammar.rules.size();) {
            if (grammar.rules[z].name == grammar.rules[i].name) {
                grammar.rules[i].alternatives += grammar.rules[z].alternatives;
                grammar.rules.removeAt(z);
            } else {
                ++z;
            }
        }
    }

    QSet<QString> nonterminals, terminals;
    const auto appendUnique = [](QStringList &list, QSet<QString> &known, const QString &name) {
        const qsizetype before = known.size();
        known.insert(name);
        if (known.size() != before)
            list.append(name);
    };
    for (Rule &rule : grammar.rules) {
        appendUnique(grammar.nonterminals, nonterminals, rule.name);
        // the generated parser builds the derivation tree
        const QString start = QLatin1String("$$ = {Content:\"") + escapeQuotes(rule.name) + QLatin1String("\", Nodes:[ ");
        for (Alternative &alternative : rule.alternatives) {
            QString &action = alternative.action;
            action = start;
            if (alternative.symbols.isEmpty())
                action += QLatin1String("{Content:\"EPSILON\", Nodes:[]}");
            for (int t = 0; t < alternative.symbols.size(); ++t) {
                const Symbol &symbol = alternative.symbols[t];
                if (t > 0)
                    action += QLatin1Char(',');
                if (symbol.nonterminal) {
                    action += QLatin1Char('$') + QString::number(t + 1);
                    appendUnique(grammar.nonterminals, nonterminals, symbol.name);
                } else {
                    action += QLatin1String("{Content:\"") + escapeQuotes(symbol.name) + QLatin1String("\", Nodes:[]}");
                    appendUnique(grammar.terminals, terminals, symbol.name);
                }
            }
            action += QLatin1String(" ] };");
        }
    }

    const auto length = [](const QString &name) {
        return name == QLatin1String("ASCII") ? qsizetype(1) : name.size();
    };
    std::stable_sort(grammar.terminals.begin(), grammar.terminals.end(),
                     [&](const QString &a, const QString &b) { return length(a) > length(b); });
    std::stable_sort(grammar.nonterminals.begin(), grammar.nonterminals.end(),
                     [](const QString &a, const QString &b) { return a.size() > b.size(); });

    bool hasSpaces = false;
    for (const QString &terminal : std::as_const(grammar.terminals)) {
        grammar.lex.append({terminal == QLatin1String("ASCII") ? QStringLiteral("[^\\t\\r\\n\\s]")
                                                               : js::escapeRegExp(terminal),
                            terminal});
        hasSpaces = hasSpaces || terminal.contains(NoBreakSpace);
    }
    grammar.lex.append({hasSpaces ? QStringLiteral("[\\t\\r\\n]") : QStringLiteral("[\\t\\r\\n\\s]"),
                        QStringLiteral("IGNORE")});
    if (!grammar.rules.isEmpty())
        grammar.start = grammar.rules[0].name;
    return grammar;
}

QString bnfToText(const Grammar &grammar)
{
    qsizetype width = 0;
    for (const Rule &rule : grammar.rules)
        width = std::max(width, rule.name.size());
    QString text;
    for (const Rule &rule : grammar.rules) {
        text += rule.name.leftJustified(width) + QStringLiteral(" -> ");
        if (rule.alternatives.isEmpty())
            text += QStringLiteral("EPSILON ");
        for (int z = 0; z < rule.alternatives.size(); ++z) {
            if (z > 0)
                text += QStringLiteral("| ");
            if (rule.alternatives[z].symbols.isEmpty())
                text += QStringLiteral("EPSILON ");
            for (const Symbol &symbol : rule.alternatives[z].symbols) {
                const QString &name = symbol.name;
                const bool quote = name.contains(NoBreakSpace) || name.contains(QLatin1String("->"))
                    || name.contains(QLatin1String("...")) || name.contains(QLatin1Char('|'));
                text += quote ? QLatin1Char('\'') + QString(name).replace(NoBreakSpace, QLatin1Char(' ')) + QLatin1Char('\'')
                              : name;
                text += QLatin1Char(' ');
            }
        }
        text += QLatin1Char('\n');
    }
    return text;
}

// --- random words -------------------------------------------------------------------------------

namespace {

constexpr int MaxDepth = 2000;

class RandomWordGenerator {
public:
    explicit RandomWordGenerator(const QList<Rule> &rules) : m_rules(rules)
    {
        for (const Rule &rule : rules) {
            QList<double> weights;
            for (const Alternative &alternative : rule.alternatives)
                weights.append(100.0 / double(alternative.symbols.size() + 1));
            m_weights.append(weights);
        }
    }

    QStringList run()
    {
        m_word.clear();
        return !m_rules.isEmpty() && choose(0, 0) ? m_word : QStringList();
    }

private:
    static int pick(const QList<double> &weights)
    {
        double sum = 0;
        for (double weight : weights)
            sum += weight;
        if (weights.isEmpty() || sum < 1)
            return -1;
        const double choice = js::random() * sum;
        double cumulated = 0;
        for (int i = 0; i < weights.size(); ++i) {
            cumulated += weights[i];
            if (choice <= cumulated)
                return i;
        }
        return -1;
    }

    bool choose(int index, int depth)
    {
        if (depth > MaxDepth)
            return false;
        const Rule &rule = m_rules.at(index);
        QList<double> &weights = m_weights[index];
        // recursive alternatives become less likely with every use
        for (int i = 0; i < rule.alternatives.size(); ++i)
            for (const Symbol &symbol : rule.alternatives[i].symbols)
                if (symbol.name == rule.name)
                    weights[i] /= 2;
        const int picked = pick(weights);
        if (picked < 0)
            return false;
        for (int i = 0; i < weights.size(); ++i)
            if (i != picked)
                weights[i] *= 1.2;
        for (const Symbol &symbol : rule.alternatives[picked].symbols) {
            if (!symbol.nonterminal) {
                m_word.append(symbol.name);
                continue;
            }
            for (int z = 0; z < m_rules.size(); ++z) {
                if (m_rules[z].name == symbol.name) {
                    if (!choose(z, depth + 1))
                        return false;
                    break;
                }
            }
        }
        return true;
    }

    const QList<Rule> m_rules;
    QList<QList<double>> m_weights;
    QStringList m_word;
};

} // namespace

QStringList randomWord(const QList<Rule> &rules)
{
    const QStringList p1 = RandomWordGenerator(rules).run();
    const QStringList p2 = RandomWordGenerator(rules).run();
    const QStringList p3 = RandomWordGenerator(rules).run();
    if (p1.size() > p2.size())
        return p1.size() > p3.size() ? p1 : p3;
    if (p2.size() > p1.size())
        return p2.size() > p3.size() ? p2 : p3;
    return p1;
}

} // namespace flaci
