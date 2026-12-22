#include "jison.h"
#include "lookahead.h"

#include <QHash>
#include <QMap>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>

namespace flaci::generator {

namespace {

const QString EndSymbol = QStringLiteral("$end");
const QString AcceptSymbol = QStringLiteral("$accept");
const QString ErrorSymbol = QStringLiteral("error");

/// White space of JavaScript's String.prototype.trim.
bool isJsSpace(QChar c) { return (c.isSpace() && c != QChar(0x85)) || c == QChar(0xfeff); }

/// Removes surrounding white space except non-breaking blanks, which stand for blanks in terminals.
QString trimHandle(const QString &text)
{
    const auto isSpace = [](QChar c) { return isJsSpace(c) && c != QChar(0xa0); };
    qsizetype begin = 0, end = text.size();
    while (begin < end && isSpace(text[begin]))
        ++begin;
    while (end > begin && isSpace(text[end - 1]))
        --end;
    return text.mid(begin, end - begin);
}

/// JSON.stringify of a string.
QString quoted(const QString &text)
{
    QString result = QStringLiteral("\"");
    for (qsizetype i = 0; i < text.size(); ++i) {
        const QChar c = text[i];
        switch (c.unicode()) {
        case '"': result += QLatin1String("\\\""); break;
        case '\\': result += QLatin1String("\\\\"); break;
        case '\b': result += QLatin1String("\\b"); break;
        case '\f': result += QLatin1String("\\f"); break;
        case '\n': result += QLatin1String("\\n"); break;
        case '\r': result += QLatin1String("\\r"); break;
        case '\t': result += QLatin1String("\\t"); break;
        default:
            if (c.isHighSurrogate() && i + 1 < text.size() && text[i + 1].isLowSurrogate())
                result += QStringView(text).mid(i++, 2);
            else if (c.unicode() < 0x20 || c.isSurrogate())
                result += QStringLiteral("\\u%1").arg(int(c.unicode()), 4, 16, QLatin1Char('0'));
            else
                result += c;
        }
    }
    return result + QLatin1Char('"');
}

struct Production {
    QString symbol;
    QStringList handle; ///< {""} for an empty right hand side
    QString toString() const { return symbol + QLatin1String(" -> ") + handle.join(QLatin1Char(' ')); }
};

struct Action {
    enum Type { Goto = 0, Shift = 1, Reduce = 2, Accept = 3 };
    Type type = Goto;
    int target = 0;
};

struct Item {
    int production = 0;
    int dot = 0;
    bool operator==(const Item &) const = default;
    auto operator<=>(const Item &) const = default;
};
size_t qHash(const Item &item, size_t seed = 0) { return qHashMulti(seed, item.production, item.dot); }

struct State {
    QList<Item> items;
    QList<Item> reductions;
    QHash<QString, int> edges;
    /// Right hand side -> symbols of the lookahead grammar whose rules end in this state. As in
    /// Jison, rules with the same right hand side share their lookaheads.
    QHash<QString, QList<int>> paths;
};

class LalrGenerator {
public:
    explicit LalrGenerator(const JisonGrammar &grammar) : m_grammar(grammar) {}

    Result generate()
    {
        buildProductions();
        augment();
        addUnusedTokens();
        buildLexer();
        buildStates();
        buildLookaheads();
        buildTable();
        m_result.code = module();
        m_result.parseTable = parseTable();
        m_result.parseTableHtml = tableHtml();
        return m_result;
    }

private:
    bool isNonterminal(const QString &symbol) const { return m_nonterminals.contains(symbol); }
    QString markedSymbol(const Item &item) const { return m_productions[item.production].handle.value(item.dot); }

    void addSymbol(const QString &name)
    {
        if (name.isEmpty() || m_ids.contains(name))
            return;
        m_ids.insert(name, int(m_symbols.size()) + 2); // 0 and 1 are $accept and $end
        m_symbols.append(name);
        m_idOrder.append(name);
    }

    void buildProductions();
    QString translateAction(const QString &code, const QStringList &handle) const;
    void augment();
    void addUnusedTokens();
    void buildLexer();
    void buildStates();
    State closure(const QList<Item> &kernel) const;
    void buildLookaheads();
    void buildTable();
    QString describe(const Action &action) const;

    QString module() const;
    QString tableJson() const;
    ParseTable parseTable() const;
    QString tableHtml() const;

    const JisonGrammar &m_grammar;
    SyntaxCheck m_check;
    Result m_result;

    QStringList m_symbols;     ///< by id
    QHash<QString, int> m_ids;
    QStringList m_idOrder; ///< keys of m_ids in the order of insertion
    QMap<int, QString> m_terminals;
    QSet<QString> m_nonterminals;
    QHash<QString, QList<int>> m_productionsOf;
    QList<Production> m_productions; ///< 0 is $accept -> start $end
    bool m_errorRecovery = false;
    QString m_parserActions;
    QString m_lexerActions;
    QStringList m_lexerRules;

    QList<State> m_states;
    LookaheadGrammar m_lookaheads;
    QList<QMap<int, Action>> m_table;
};

void LalrGenerator::buildProductions()
{
    m_productions.append(Production{});
    QStringList actions{m_grammar.actionInclude, QStringLiteral("var $$ = arguments[5],$0=arguments[5].length;"),
                        QStringLiteral("switch(arguments[4]) {")};
    addSymbol(ErrorSymbol);
    for (const JisonGrammar::Rule &rule : m_grammar.rules) {
        addSymbol(rule.name);
        m_nonterminals.insert(rule.name);
        for (const JisonGrammar::Alternative &alternative : rule.alternatives) {
            const QStringList handle = trimHandle(alternative.handle).split(QLatin1Char(' '));
            for (const QString &symbol : handle)
                addSymbol(symbol);
            m_errorRecovery = m_errorRecovery || handle.contains(ErrorSymbol);
            const int number = int(m_productions.size());
            actions.append(translateAction(
                QStringLiteral("case %1:").arg(number) + alternative.action + QLatin1String("\nbreak;"), handle));
            m_productions.append({rule.name, handle});
            m_productionsOf[rule.name].append(number);
        }
    }
    for (qsizetype i = 0; i < m_symbols.size(); ++i)
        if (!isNonterminal(m_symbols[i]))
            m_terminals.insert(int(i) + 2, m_symbols[i]);
    actions.append(QStringLiteral("}"));
    m_parserActions = actions.join(QLatin1Char('\n'));
    m_check.functionBody(m_parserActions);
}

/// Replaces $$, $1 and $name in a semantic action.
QString LalrGenerator::translateAction(const QString &code, const QStringList &handle) const
{
    static const QRegularExpression named(QStringLiteral(R"(\$([a-zA-Z][a-zA-Z0-9_]*))"));
    static const QRegularExpression result(QStringLiteral(R"(\$(?:0|\$))"));
    static const QRegularExpression numbered(QStringLiteral(R"(\$([0-9]+))"));

    // "e" and "e1" name the first occurrence of e, "e2" the second one, …
    QHash<QString, int> positions, count;
    for (qsizetype i = 0; i < handle.size(); ++i) {
        const QString &symbol = handle[i];
        const int position = int(i) + 1;
        if (positions.contains(symbol)) {
            if (const auto it = count.find(symbol); it != count.end())
                positions.insert(symbol + QString::number(++*it), position);
        } else {
            positions.insert(symbol, position);
            positions.insert(symbol + QLatin1Char('1'), position);
            count.insert(symbol, 1);
        }
    }
    QString text;
    qsizetype end = 0;
    for (auto it = named.globalMatch(code); it.hasNext();) {
        const QRegularExpressionMatch match = it.next();
        text += QStringView(code).mid(end, match.capturedStart() - end);
        const int position = positions.value(match.captured(1));
        text += position ? QLatin1Char('$') + QString::number(position) : match.captured(1);
        end = match.capturedEnd();
    }
    text += QStringView(code).mid(end);
    text.replace(result, QStringLiteral("this.$"));
    return text.replace(numbered, QStringLiteral("$$[$0-%1+\\1-1]").arg(handle.size()));
}

void LalrGenerator::augment()
{
    if (m_productions.size() < 2)
        throw Error(QStringLiteral("TypeError: Cannot read properties of undefined (reading 'symbol')"));
    m_productions[0] = {AcceptSymbol, {m_productions[1].symbol, EndSymbol}};
    m_symbols.prepend(EndSymbol);
    m_symbols.prepend(AcceptSymbol);
    m_ids.insert(AcceptSymbol, 0);
    m_ids.insert(EndSymbol, 1);
    m_idOrder << AcceptSymbol << EndSymbol;
    m_nonterminals.insert(AcceptSymbol);
}

void LalrGenerator::addUnusedTokens()
{
    for (const QString &token : m_grammar.tokenNames) {
        if (m_symbols.contains(token))
            continue;
        const int id = int(m_symbols.size());
        m_symbols.append(token);
        m_terminals.insert(id, token);
        m_ids.insert(token, id);
        m_idOrder.append(token);
    }
}

void LalrGenerator::buildLexer()
{
    static const QRegularExpression returned(QStringLiteral("return '([^']+)'"));
    QHash<QString, int> tokens;
    for (auto it = m_terminals.cbegin(); it != m_terminals.cend(); ++it)
        tokens.insert(it.value(), it.key());

    QStringList actions{QString(), QStringLiteral("switch(arguments[2]) {")};
    for (qsizetype i = 0; i < m_grammar.lexRules.size(); ++i) {
        const QString source = QLatin1String("^(") + m_grammar.lexRules[i].first + QLatin1Char(')');
        m_check.regExp(source);
        m_lexerRules.append(QLatin1Char('/') + regExpSource(source) + QLatin1Char('/'));
        QString action = m_grammar.lexRules[i].second;
        const QRegularExpressionMatch match = returned.match(action);
        if (match.hasMatch() && tokens.contains(match.captured(1)))
            action.replace(match.capturedStart(), match.capturedLength(),
                           QLatin1String("return ") + QString::number(tokens.value(match.captured(1))));
        actions.append(QStringLiteral("case %1:").arg(i) + action + QLatin1String("\nbreak;"));
    }
    actions.append(QStringLiteral("}"));
    m_lexerActions = actions.join(QLatin1Char('\n'));
    for (const char *variable : {"yytext", "yyleng", "yylineno"})
        m_lexerActions.replace(QLatin1String(variable), QLatin1String("yy_.") + QLatin1String(variable));
    m_check.functionBody(m_lexerActions);
}

State LalrGenerator::closure(const QList<Item> &kernel) const
{
    State state;
    QSet<Item> known;
    QSet<QString> expanded;
    for (QList<Item> set = kernel; !set.isEmpty();) {
        state.items += set;
        known.unite(QSet<Item>(set.begin(), set.end()));
        QList<Item> queue;
        for (const Item &item : std::as_const(set)) {
            const QString symbol = markedSymbol(item);
            if (symbol.isEmpty()) {
                state.reductions.append(item);
            } else if (isNonterminal(symbol) && !expanded.contains(symbol)) {
                for (int production : m_productionsOf.value(symbol))
                    if (!known.contains({production, 0}))
                        queue.append({production, 0});
                expanded.insert(symbol);
            }
        }
        set = queue;
    }
    return state;
}

void LalrGenerator::buildStates()
{
    // Equal kernels have equal closures, so the kernel identifies a state.
    QHash<QList<Item>, int> known;
    m_states.append(closure({{0, 0}}));
    for (qsizetype current = 0; current < m_states.size(); ++current) {
        QStringList symbols;
        QHash<QString, QList<Item>> kernels;
        for (const Item &item : std::as_const(m_states[current].items)) {
            const QString symbol = markedSymbol(item);
            if (symbol.isEmpty() || symbol == EndSymbol)
                continue;
            if (!kernels.contains(symbol))
                symbols.append(symbol);
            kernels[symbol].append({item.production, item.dot + 1});
        }
        for (const QString &symbol : std::as_const(symbols)) {
            const QList<Item> &kernel = kernels[symbol];
            QList<Item> key = kernel;
            std::sort(key.begin(), key.end());
            if (!known.contains(key)) {
                known.insert(key, int(m_states.size()));
                m_states.append(closure(kernel));
            }
            m_states[current].edges.insert(symbol, known.value(key));
        }
    }
}

void LalrGenerator::buildLookaheads()
{
    for (int start = 0; start < m_states.size(); ++start) {
        const QList<Item> items = m_states[start].items;
        for (const Item &item : items) {
            if (item.dot != 0)
                continue;
            const Production &production = m_productions[item.production];
            const int symbol = m_lookaheads.symbol(start, production.symbol);
            QList<int> path;
            int state = start;
            bool complete = false; // an empty symbol ends a handle
            for (const QString &name : production.handle) {
                complete = complete || name.isEmpty();
                if (!complete)
                    path.append(m_lookaheads.symbol(state, name));
                state = m_states[state].edges.value(name, state);
            }
            m_lookaheads.addRule(symbol, path);
            m_states[state].paths[production.handle.join(QLatin1Char(' '))].append(symbol);
        }
    }
    m_lookaheads.compute();
}

void LalrGenerator::buildTable()
{
    for (int number = 0; number < m_states.size(); ++number) {
        const State &state = m_states[number];
        QMap<int, Action> row;
        for (auto it = state.edges.cbegin(); it != state.edges.cend(); ++it)
            row.insert(m_ids.value(it.key()), {isNonterminal(it.key()) ? Action::Goto : Action::Shift, it.value()});
        for (const Item &item : state.items)
            if (markedSymbol(item) == EndSymbol)
                row.insert(m_ids.value(EndSymbol), {Action::Accept, 0});

        for (const Item &item : state.reductions) {
            const Production &production = m_productions[item.production];
            QStringList lookaheads;
            if (item.production == 0)
                lookaheads.append(EndSymbol);
            QSet<QString> seen(lookaheads.begin(), lookaheads.end());
            for (int symbol : state.paths.value(production.handle.join(QLatin1Char(' ')))) {
                for (int follower : m_lookaheads.follow(symbol)) {
                    const QString &name = m_lookaheads.name(follower);
                    if (!seen.contains(name)) {
                        seen.insert(name);
                        lookaheads.append(name);
                    }
                }
            }
            // Conflicts are resolved in favour of the action that is already there: shift before
            // reduce, and the first reduction.
            const Action reduce{Action::Reduce, item.production};
            for (const QString &symbol : std::as_const(lookaheads)) {
                const int id = m_ids.value(symbol);
                const auto existing = row.constFind(id);
                if (existing == row.constEnd()) {
                    row.insert(id, reduce);
                    continue;
                }
                ++m_result.conflicts;
                m_result.log += QStringLiteral("Conflict in grammar (state:") + QString::number(number)
                    + QLatin1String(", token:") + symbol + QLatin1String(")\n  ") + describe(reduce)
                    + QLatin1String("\n  ") + describe(*existing) + QLatin1Char('\n');
            }
        }
        m_table.append(row);
    }
}

QString LalrGenerator::describe(const Action &action) const
{
    switch (action.type) {
    case Action::Shift: // Jison prints the symbol with the number of the next state
        return QLatin1String("shift ") + m_symbols.value(action.target, QStringLiteral("undefined"));
    case Action::Reduce: return QLatin1String("reduce by ") + m_productions[action.target].toString();
    default: return QStringLiteral("accept");
    }
}

// --- output ---------------------------------------------------------------------------------------

QString LalrGenerator::tableJson() const
{
    QStringList rows;
    for (const QMap<int, Action> &row : m_table) {
        QStringList cells;
        for (auto it = row.cbegin(); it != row.cend(); ++it) {
            const QString target = QString::number(it->target);
            const QString value = it->type == Action::Goto ? target
                : it->type == Action::Accept             ? QStringLiteral("[3]")
                                                         : QStringLiteral("[%1,%2]").arg(it->type).arg(target);
            cells.append(QStringLiteral("\"%1\":").arg(it.key()) + value);
        }
        rows.append(QLatin1Char('{') + cells.join(QLatin1Char(',')) + QLatin1Char('}'));
    }
    return QLatin1Char('[') + rows.join(QLatin1Char(',')) + QLatin1Char(']');
}

QString LalrGenerator::module() const
{
    const auto id = [this](const QString &symbol) {
        const auto it = m_ids.constFind(symbol);
        return it == m_ids.constEnd() ? QStringLiteral("null") : QString::number(*it);
    };
    QStringList symbols, terminals, productions{QStringLiteral("0")};
    for (const QString &symbol : js::objectKeyOrder(m_idOrder))
        symbols.append(quoted(symbol) + QLatin1Char(':') + id(symbol));
    for (auto it = m_terminals.cbegin(); it != m_terminals.cend(); ++it)
        terminals.append(QStringLiteral("\"%1\":").arg(it.key()) + quoted(it.value()));
    for (const Production &production : m_productions.mid(1)) {
        const qsizetype length = production.handle.constFirst().isEmpty() ? 0 : production.handle.size();
        productions.append(QLatin1Char('[') + id(production.symbol) + QStringLiteral(",%1]").arg(length));
    }
    const QChar comma = QLatin1Char(',');
    return QLatin1String("/* Jison generated parser */\nvar parser = (function(){") + m_grammar.globalCode
        + QLatin1String("\nvar parser = {trace: function trace () { },\nyy: {},\nsymbols_: {") + symbols.join(comma)
        + QLatin1String("},\nterminals_: {") + terminals.join(comma) + QLatin1String("},\nproductions_: [")
        + productions.join(comma)
        + QLatin1String("],\nperformAction: function anonymous(yytext,yyleng,yylineno,yy\n) {\n") + m_parserActions
        + QLatin1String("\n},\ntable: ") + tableJson() + QLatin1String(",\n") + QString::fromUtf8(ParserRuntime)
        + QString::fromUtf8(LexerRuntime) + QLatin1String("lexer.performAction = function anonymous(yy,yy_\n) {\n")
        + m_lexerActions + QLatin1String("\n};\nlexer.rules = [") + m_lexerRules.join(comma)
        + QLatin1String("];return lexer;})()\nparser.lexer = lexer;\nreturn parser;\n})();");
}

QString LalrGenerator::tableHtml() const
{
    const ParseTable &table = m_result.parseTable;
    QString html = QStringLiteral("<table border=\"1\"><thead><tr><th>&#8595;states</th>");
    for (const QString &name : table.terminals)
        html += QLatin1String("<th>") + name + QLatin1String("</th>");
    for (const QString &name : table.nonterminals)
        html += QLatin1String("<th class=\"nonterm nt-") + name + QLatin1String("\"\">") + name + QLatin1String("</th>");
    html += QLatin1String("</tr></thead>");
    for (qsizetype i = 0; i < table.rows.size(); ++i) {
        const QString row = QString::number(i);
        html += QStringLiteral("<tr><td class=\"row_%1 state\" id=\"state_%1\">%1</td>").arg(row);
        for (qsizetype k = 0; k < table.rows[i].size(); ++k) {
            const QString &cell = table.rows[i][k];
            const bool terminal = k < table.terminals.size();
            if (cell.isEmpty()) {
                html += terminal ? QLatin1String("<td>&nbsp;</td>") : QLatin1String("<td class=\"nonterm\">&nbsp;</td>");
                continue;
            }
            const QString id = QString::number(
                m_ids.value(terminal ? table.terminals[k] : table.nonterminals[k - table.terminals.size()]));
            if (terminal) // the original does not close these cells
                html += QStringLiteral("<td id=\"act-%1-%2\" class=\"row_%1  action\" style=\"%3\">"
                                       "<span class=\"action_%4\">%5</span>")
                            .arg(row, id, cell == QLatin1String("a") ? QStringLiteral("background:#dfd") : QString(),
                                 cell.left(1), cell);
            else
                html += QStringLiteral("<td class=\"nonterm nt-%1\">%2</td>").arg(id, cell);
        }
        html += QLatin1String("</tr>");
    }
    return html + QLatin1String("</table>");
}

ParseTable LalrGenerator::parseTable() const
{
    ParseTable table;
    QStringList names = m_symbols;
    js::sort(names);
    names.removeFirst(); // $accept
    for (const QString &name : std::as_const(names)) {
        if (isNonterminal(name))
            table.nonterminals.append(name);
        else if (name != ErrorSymbol || m_errorRecovery)
            table.terminals.append(name);
    }
    for (const QMap<int, Action> &row : m_table) {
        QStringList cells;
        const auto addCells = [&](const QStringList &symbols, bool gotos) {
            for (const QString &symbol : symbols) {
                const auto it = row.constFind(m_ids.value(symbol));
                if (it == row.constEnd() || (it->type == Action::Goto) != gotos)
                    cells.append(QString());
                else if (it->type == Action::Accept)
                    cells.append(QStringLiteral("a"));
                else
                    cells.append(QLatin1String(gotos ? "" : it->type == Action::Shift ? "s" : "r")
                                 + QString::number(it->target));
            }
        };
        addCells(table.terminals, false);
        addCells(table.nonterminals, true);
        table.rows.append(cells);
    }
    return table;
}

} // namespace

QString regExpSource(const QString &source)
{
    QString result;
    bool inClass = false, escaped = false;
    for (const QChar c : source) {
        const bool wasEscaped = std::exchange(escaped, !escaped && c == QLatin1Char('\\'));
        QString terminator;
        switch (c.unicode()) {
        case '\n': terminator = QStringLiteral("\\n"); break;
        case '\r': terminator = QStringLiteral("\\r"); break;
        case 0x2028: terminator = QStringLiteral("\\u2028"); break;
        case 0x2029: terminator = QStringLiteral("\\u2029"); break;
        default: break;
        }
        if (!terminator.isEmpty()) { // must not appear in a literal, even after a backslash
            if (wasEscaped)
                result.chop(1);
            result += terminator;
            continue;
        }
        if (!wasEscaped) {
            if (c == QLatin1Char('/') && !inClass)
                result += QLatin1Char('\\');
            else if (c == QLatin1Char('['))
                inClass = true;
            else if (c == QLatin1Char(']'))
                inClass = false;
        }
        result += c;
    }
    return result;
}

Result generate(const JisonGrammar &grammar) { return LalrGenerator(grammar).generate(); }

} // namespace flaci::generator
