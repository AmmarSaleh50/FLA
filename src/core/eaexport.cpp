// Automata to grammars, regular expressions and LaTeX.
#include "ea.h"
#include "grammar.h"

#include <QMap>
#include <cmath>
#include <functional>
#include <ranges>
#include <tuple>

namespace flaci {

QString eaToGrammar(const Automaton &a)
{
    Grammar g;
    g.terminals = a.alphabet;
    const auto add = [&](const State &state) {
        Rule rule{state.name, {}};
        for (const Transition &transition : state.transitions) {
            const State *target = a.stateById(transition.target);
            if (!target)
                throw Error(QStringLiteral("Transition to an unknown state"));
            const Symbol next{target->name, true};
            for (const Label &label : transition.labels) {
                if (label.read.isEmpty()) {
                    rule.alternatives.append(Alternative{{next}, {}});
                    if (target->final)
                        rule.alternatives.append(Alternative{});
                } else {
                    rule.alternatives.append(Alternative{{Symbol{label.read, false}, next}, {}});
                    if (target->final)
                        rule.alternatives.append(Alternative{{Symbol{label.read, false}}, {}});
                }
            }
        }
        if (state.start) {
            g.start = state.name;
            if (state.final)
                rule.alternatives.append(Alternative{});
        }
        g.nonterminals.append(state.name);
        g.rules.append(rule);
    };
    for (const State &state : a.states)
        if (state.start)
            add(state);
    for (const State &state : a.states)
        if (!state.start)
            add(state);
    return bnfToText(g);
}

// --- pushdown automata: triple construction ------------------------------------------------------

namespace {

/// Splits transitions pushing more than two symbols into chains of new states.
void normalizePushdownLength(Automaton &a)
{
    const auto addState = [&a]() {
        State state;
        state.id = a.maxId() + 1;
        state.name = QStringLiteral("q%1").arg(state.id - 1);
        a.states.append(state);
        return state.id;
    };
    const auto connect = [&a](int source, int target, const Label &label) {
        Transition transition;
        transition.source = source;
        transition.target = target;
        transition.labels.append(label);
        a.stateById(source)->transitions.append(transition);
    };
    const qsizetype originalStates = a.states.size();
    for (qsizetype s = 0; s < originalStates; ++s) {
        for (qsizetype t = 0; t < a.states[s].transitions.size(); ++t) {
            const Transition transition = a.states[s].transitions[t];
            QList<Label> kept;
            for (const Label &label : transition.labels) {
                const qsizetype length = label.push.size();
                if (length <= 2) {
                    kept.append(label);
                    continue;
                }
                int current = addState();
                QStringList pair = label.push.mid(length - 2);
                connect(transition.source, current, Label::stack(label.top, label.read, pair));
                for (qsizetype offset = 1; length - offset >= 2; ++offset) {
                    const QString top = pair[0];
                    pair = label.push.mid(length - offset - 2, 2);
                    // The original leads back to the source state here, which is only right for loops.
                    const int next = length - offset == 2 ? transition.target : addState();
                    connect(current, next, Label::stack(top, QString(), pair));
                    current = next;
                }
            }
            a.states[s].transitions[t].labels = kept;
        }
    }
}

} // namespace

QString kaToGrammar(const Automaton &automaton)
{
    Automaton a;
    {
        LayoutSuspender suspend; // positions do not matter here
        a = build6from7tupleKA(automaton);
    }
    normalizePushdownLength(a);

    QStringList rules;
    QStringList referenced;
    QStringList defined;
    const auto remember = [](QStringList &list, const QString &name) {
        if (!list.contains(name))
            list.append(name);
    };
    const auto escape = [](const QString &text) {
        return js::replaceFirst(text, QStringLiteral("|"), QStringLiteral("¦"));
    };
    const auto triple = [](const State &from, const QString &symbol, const State &to) {
        return from.name + QLatin1Char('_') + symbol + QLatin1Char('_') + to.name;
    };
    const auto add = [&](const QString &lhs, const QString &rhs) {
        remember(defined, escape(lhs));
        rules.append(escape(lhs) + QStringLiteral(" -> ") + escape(rhs));
    };
    for (const State &state : std::as_const(a.states)) {
        if (state.start) {
            for (const State &other : std::as_const(a.states)) {
                const QString rhs = escape(triple(state, a.stackAlphabet[0], other));
                remember(referenced, rhs);
                remember(defined, escape(state.name));
                rules.prepend(escape(state.name) + QStringLiteral(" -> ") + rhs);
            }
        }
        for (const Transition &transition : state.transitions) {
            const State *target = std::as_const(a).stateById(transition.target);
            if (!target)
                throw Error(QStringLiteral("Transition to an unknown state"));
            for (const Label &label : transition.labels) {
                const QString input = label.read.isEmpty() ? QStringLiteral("EPSILON") : label.read;
                if (label.push.isEmpty()) {
                    add(triple(state, label.top, *target), input);
                } else if (label.push.size() == 1) {
                    for (const State &end : std::as_const(a.states)) {
                        const QString next = triple(*target, label.push[0], end);
                        remember(referenced, escape(next));
                        add(triple(state, label.top, end), input + QLatin1Char(' ') + next);
                    }
                } else {
                    for (const State &end : std::as_const(a.states)) {
                        for (const State &middle : std::as_const(a.states)) {
                            const QString first = triple(*target, label.push[0], middle);
                            const QString second = triple(middle, label.push[1], end);
                            remember(referenced, escape(first));
                            remember(referenced, escape(second));
                            add(triple(state, label.top, end),
                                input + QLatin1Char(' ') + first + QLatin1Char(' ') + second);
                        }
                    }
                }
            }
        }
    }
    for (const QString &name : std::as_const(referenced))
        if (!defined.contains(name))
            rules.append(name + QStringLiteral(" -> ") + name);
    return bnfToText(parseBNF(rules.join(QLatin1Char('\n')) + QLatin1Char('\n')));
}

// --- regular expressions: Kleene's construction with simplification ------------------------------

namespace {

/// Either a plain word (no operator) or a set combined by one of | ? * + & (concatenation).
struct Expression {
    QString text;
    QChar op;
    QList<Expression> set;

    bool isWord() const { return op.isNull(); }
    bool isEmptyWord() const { return isWord() && text.isEmpty(); }
    bool is(char c) const { return op == QLatin1Char(c); }
    bool isRepetition() const { return is('*') || is('+') || is('?'); }
};

Expression word(const QString &text) { return {text, {}, {}}; }
Expression combine(char op, const QList<Expression> &set) { return {{}, QLatin1Char(op), set}; }

QString format(const Expression &e)
{
    if (e.isWord())
        return e.text;
    QString result;
    bool range = e.set.size() > 2 && !e.is('&');
    for (qsizetype i = 0; i < e.set.size(); ++i) {
        const QString part = format(e.set[i]);
        if (i > 0 && !e.is('&') && !e.set.isEmpty() && !result.isEmpty())
            result += QLatin1Char('|');
        result += part;
        // The original only compared the first and the last element.
        range = range && part.size() == 1 && e.set[0].text.size() == 1
            && part[0].unicode() == e.set[0].text[0].unicode() + i;
    }
    if (range)
        result = QStringLiteral("[%1-%2]").arg(e.set.first().text, e.set.last().text);
    else if (!e.is('&') && result.size() > 1)
        result = QLatin1Char('(') + result + QLatin1Char(')');
    if (!result.isEmpty() && e.isRepetition())
        result += e.op;
    return result;
}

int compare(const Expression &a, const Expression &b)
{
    if (a.isWord() != b.isWord())
        return a.isWord() ? -1 : 1;
    if (!a.isWord()) {
        if (a.op != b.op)
            return a.op < b.op ? -1 : 1;
        if (a.set.size() != b.set.size())
            return a.set.size() < b.set.size() ? -1 : 1;
    }
    const QString fa = format(a);
    const QString fb = format(b);
    return fa < fb ? -1 : (fa > fb ? 1 : 0);
}

/// Tries to multiply a concatenation out, e.g. a(b|c) -> ab|ac, if that is shorter.
bool expandConcatenation(Expression &s)
{
    for (const Expression &part : std::as_const(s.set)) {
        const bool simple = part.isWord()
            || ((part.is('|') || part.is('?'))
                && std::all_of(part.set.cbegin(), part.set.cend(), [](const Expression &e) { return e.isWord(); }));
        if (!simple)
            return false;
    }
    QStringList words{QString()};
    for (const Expression &part : std::as_const(s.set)) {
        QStringList next;
        for (const QString &prefix : std::as_const(words)) {
            if (part.isWord()) {
                next.append(prefix + part.text);
                continue;
            }
            for (const Expression &option : part.set)
                next.append(prefix + option.text);
            if (part.is('?'))
                next.append(prefix);
        }
        words = next;
    }
    Expression expanded = combine(words.removeAll(QString()) > 0 ? '?' : '|', {});
    for (const QString &text : std::as_const(words))
        expanded.set.append(word(text));
    if (format(expanded).size() - 2 < format(s).size()) {
        std::stable_sort(expanded.set.begin(), expanded.set.end(),
                         [](const Expression &a, const Expression &b) { return compare(a, b) < 0; });
        s = expanded;
    }
    return true;
}

QString bracketed(const QString &text) { return QLatin1Char('(') + text + QLatin1Char(')'); }

/// Merges neighbours of a concatenation: aa* -> a+, a*a* -> a*, a?a* -> a*, …
void mergeNeighbours(Expression &s)
{
    const QChar star = QLatin1Char('*');
    for (qsizetype i = s.set.size() - 2; i >= 0; --i) {
        const Expression a = s.set[i];
        const Expression b = s.set[i + 1];
        const QString ta = format(a);
        const QString tb = format(b);
        if (a.isWord() && b.isWord())
            continue;
        if (a.isWord()) {
            if (tb == ta + star || tb == bracketed(ta) + star) {
                s.set[i + 1].op = QLatin1Char('+');
                s.set.removeAt(i);
            }
            continue;
        }
        if (b.isWord()) {
            if (ta == tb + star || ta == bracketed(tb) + star) {
                s.set[i].op = QLatin1Char('+');
                s.set.removeAt(i + 1);
            }
            continue;
        }
        const QString rest = js::replaceFirst(tb, ta.chopped(1), QString());
        const auto restIs = [&rest](char c) { return rest == QString(QLatin1Char(c)); };
        if (a.is('*')) {
            if (restIs('*') || restIs('?')) {
                s.set.removeAt(i + 1);
            } else if (restIs('+')) {
                s.set.removeAt(i);
            } else if (rest.isEmpty()) {
                s.set.removeAt(i + 1);
                s.set[i].op = QLatin1Char('+');
            }
        } else if (a.is('+') && (b.is('*') || b.is('?'))) {
            if (restIs('*') || restIs('?'))
                s.set.removeAt(i + 1);
        } else if (a.is('?') && (b.is('*') || b.is('+'))) {
            if (restIs('*') || restIs('+'))
                s.set.removeAt(i);
        } else if (b.is('*') && (a.is('&') || a.is('|'))) {
            if (js::replaceFirst(ta, tb.chopped(1), QString()).isEmpty()) {
                s.set[i + 1].op = QLatin1Char('+');
                s.set.removeAt(i);
            }
        }
    }
}

/// Drops alternatives covered by others: a|a* -> a*, a+|a? -> a*, …
void mergeAlternatives(Expression &s)
{
    for (qsizetype i = s.set.size() - 1; i >= 0; --i) {
        for (qsizetype j = s.set.size() - 1; j > i; --j) {
            const Expression a = s.set[i];
            const Expression b = s.set[j];
            const QString ta = format(a);
            const QString tb = format(b);
            if (a.isWord() && b.isWord())
                continue;
            if (a.isWord()) {
                if (tb == ta + b.op || tb == bracketed(ta) + b.op) {
                    s.set.removeAt(i);
                    break;
                }
            } else if (b.isWord()) {
                if (ta == tb + a.op || ta == bracketed(tb) + a.op)
                    s.set.removeAt(j);
            } else if (a.isRepetition() && b.isRepetition() && a.op != b.op) {
                if (js::replaceFirst(ta, tb.chopped(1), QString()) == QString(a.op)) {
                    s.set[i].op = QLatin1Char('*');
                    s.set.removeAt(j);
                }
            }
        }
    }
}

Expression solve(Expression s)
{
    if (s.isWord())
        return s;

    for (qsizetype i = s.set.size() - 1; i >= 0; --i) {
        s.set[i] = solve(s.set[i]);
        if (s.set[i].isEmptyWord()) {
            s.set.removeAt(i);
            if (s.is('+')) s.op = QLatin1Char('*');
            if (s.is('|')) s.op = QLatin1Char('?');
        } else if (!s.is('&')) {
            for (qsizetype j = i + 1; j < s.set.size(); ++j) {
                if (compare(s.set[i], s.set[j]) == 0) {
                    s.set.removeAt(i);
                    break;
                }
            }
        }
    }
    if (s.set.isEmpty())
        return word(QString());

    if (s.is('&')) { // lift nested concatenations
        QList<Expression> flat;
        for (const Expression &part : std::as_const(s.set)) {
            if (part.is('&'))
                flat += part.set;
            else
                flat.append(part);
        }
        s.set = flat;
    } else { // lift nested alternatives
        for (qsizetype i = s.set.size() - 1; i >= 0; --i) {
            const Expression subset = s.set[i];
            if (subset.isWord())
                continue;
            if (!(s.is('+') || (s.is('*') && subset.is('?')) || subset.is('|')))
                continue;
            for (const Expression &item : subset.set) {
                if (std::none_of(s.set.cbegin(), s.set.cend(),
                                 [&](const Expression &e) { return compare(e, item) == 0; }))
                    s.set.append(item);
            }
            if (s.is('+') && (subset.is('*') || subset.is('?')))
                s.op = QLatin1Char('*');
            else if (s.is('|') && subset.is('?'))
                s.op = QLatin1Char('?');
            s.set.removeAt(i);
        }
    }

    if (s.is('&') && !expandConcatenation(s))
        mergeNeighbours(s);
    if (!s.is('&'))
        mergeAlternatives(s);

    if (s.set.size() == 1) {
        const Expression only = s.set[0];
        if (s.is('|') || s.is('&'))
            return only;
        if ((s.is('+') && (only.is('?') || only.is('*'))) || (s.is('?') && (only.is('*') || only.is('+'))))
            s.op = QLatin1Char('*');
        if (!only.isWord() && !only.is('&'))
            s.set = only.set;
    }
    return s;
}

/// Kleene's recursion R(k, i, j); nullopt stands for the empty language.
class KleeneConstruction {
public:
    explicit KleeneConstruction(const Automaton &a) : m_automaton(a) {}

    std::optional<Expression> get(int k, int i, int j)
    {
        const auto key = std::make_tuple(k, i, j);
        if (const auto it = m_memo.constFind(key); it != m_memo.constEnd())
            return *it;
        const std::optional<Expression> result = k == 0 ? direct(i, j) : step(k, i, j);
        m_memo.insert(key, result);
        return result;
    }

private:
    std::optional<Expression> direct(int i, int j) const
    {
        const int target = m_automaton.states[j].id;
        for (const Transition &transition : m_automaton.states[i].transitions) {
            if (transition.target != target)
                continue;
            if (transition.labels.size() == 1 && transition.labels[0].read.isEmpty())
                return word(QString());
            Expression result = combine(i == j ? '?' : '|', {});
            for (const Label &label : transition.labels) {
                if (label.read.isEmpty())
                    result.op = QLatin1Char('?');
                else
                    result.set.append(word(label.read));
            }
            return result;
        }
        if (i == j)
            return word(QString());
        return std::nullopt;
    }

    std::optional<Expression> step(int k, int i, int j)
    {
        Expression result = combine('|', {});
        if (const auto shorter = get(k - 1, i, j))
            result.set.append(*shorter);
        const auto to = get(k - 1, i, k - 1);
        const auto loop = get(k - 1, k - 1, k - 1);
        const auto from = get(k - 1, k - 1, j);
        if (to && from)
            result.set.append(combine('&', {*to, combine('*', {loop.value_or(word(QString()))}), *from}));
        if (result.set.isEmpty())
            return std::nullopt;
        return result;
    }

    const Automaton &m_automaton;
    QMap<std::tuple<int, int, int>, std::optional<Expression>> m_memo;
};

} // namespace

QString eaToRegex(const Automaton &automaton)
{
    const Automaton a = removeTrapStates(automaton);
    int start = -1;
    for (int i = 0; i < a.states.size() && start < 0; ++i)
        if (a.states[i].start)
            start = i;
    // No expression describes the empty language; the original crashes in this case.
    const Error emptyLanguage(QStringLiteral("The automaton does not accept any word"));
    if (start < 0)
        throw emptyLanguage;
    KleeneConstruction construction(a);
    Expression result = combine('|', {});
    for (const auto [i, state] : std::views::enumerate(a.states))
        if (state.final)
            if (const auto expression = construction.get(int(a.states.size()), start, i))
                result.set.append(*expression);
    if (result.set.isEmpty())
        throw emptyLanguage;
    return format(solve(result));
}

// --- LaTeX ---------------------------------------------------------------------------------------

namespace {

QString latexSymbol(const QString &symbol)
{
    if (symbol == QLatin1String("$")) return QStringLiteral("\\$");
    if (symbol == QLatin1String("|")) return QStringLiteral("$\\mid$");
    if (symbol == QLatin1String("-")) return QStringLiteral("$\\relbar$");
    if (symbol == QLatin1String("#")) return QStringLiteral("\\#");
    return symbol;
}

QString latexLabel(const Label &label)
{
    switch (label.shape) {
    case Label::Plain: return latexSymbol(label.read);
    case Label::Mealy: return latexSymbol(label.read) + QLatin1Char(',') + latexSymbol(label.write);
    case Label::Tape:
        return QStringList{latexSymbol(label.read), latexSymbol(label.write), latexSymbol(label.move)}.join(QLatin1Char(','));
    case Label::Stack: {
        QString pushed;
        for (const QString &symbol : label.push)
            pushed += latexSymbol(symbol);
        return QStringList{latexSymbol(label.top), latexSymbol(label.read), pushed}.join(QLatin1Char(','));
    }
    }
    return {};
}

/// Moves the drawing to the origin, fits it into 120x180 and mirrors the y axis.
void scaleForLatex(QList<State> &states)
{
    constexpr double Width = 120;
    constexpr double Height = 180;
    double minX = states[0].x, minY = states[0].y;
    for (const State &state : std::as_const(states)) {
        minX = std::min(minX, state.x);
        minY = std::min(minY, state.y);
    }
    double maxX = 0, maxY = 0;
    for (State &state : states) {
        state.x -= minX;
        state.y -= minY;
        maxX = std::max(maxX, state.x);
        maxY = std::max(maxY, state.y);
    }
    const double ratioX = (maxX - Width) / Width;
    const double ratioY = (maxY - Height) / Height;
    if (ratioX > 0 || ratioY > 0) {
        const double size = ratioX >= ratioY ? Width : Height;
        const double scaler = ratioX >= ratioY ? maxX : maxY;
        for (State &state : states) {
            state.x = js::round(size * (state.x * 100 / scaler) / 100 * 1000) / 1000;
            state.y = js::round(size * (state.y * 100 / scaler) / 100 * 1000) / 1000;
        }
    }
    for (State &state : states)
        state.y = -state.y;
}

} // namespace

QString automatonToLatex(const Automaton &automaton, AutomatonType type, const QString &name)
{
    Automaton a = automaton;
    if (a.states.isEmpty())
        return QString();
    scaleForLatex(a.states);
    const QString tab = QStringLiteral("    ");
    const QString kind = isPushdown(type) ? QStringLiteral("[pa]")
        : type == AutomatonType::TM       ? QStringLiteral("[tm]")
                                          : QStringLiteral("[fa]");
    QString code = QStringLiteral("\\begin{figure}\n") + tab + QStringLiteral("\\centering\n") + tab
        + QStringLiteral("\\begin{transitiongraph}") + kind;
    for (const State &state : std::as_const(a.states)) {
        const QString flags = state.start && state.final ? QStringLiteral("[sf]")
            : state.final                                ? QStringLiteral("[f]")
            : state.start                                ? QStringLiteral("[s]")
                                                         : QString();
        code += QLatin1Char('\n') + tab + tab + QStringLiteral("\\state") + flags + QLatin1Char('{') + state.name
            + QStringLiteral("}{") + js::number(state.x) + QStringLiteral("}{") + js::number(state.y) + QLatin1Char('}');
    }
    for (const State &state : std::as_const(a.states)) {
        for (const Transition &transition : state.transitions) {
            const State *target = std::as_const(a).stateById(transition.target);
            if (!target)
                continue;
            const bool returns = target != &state
                && std::any_of(target->transitions.cbegin(), target->transitions.cend(),
                               [&](const Transition &t) { return t.target == state.id; });
            QStringList labels;
            for (const Label &label : transition.labels)
                labels.append(latexLabel(label));
            code += QLatin1Char('\n') + tab + tab + QStringLiteral("\\transition")
                + (returns ? QStringLiteral("[line=left]") : QString()) + QLatin1Char('{') + state.name
                + QStringLiteral("}{") + target->name + QStringLiteral("}{") + labels.join(QLatin1Char(';'))
                + QLatin1Char('}');
        }
    }
    QString reference = name;
    for (QChar &c : reference)
        if (c.isSpace())
            c = QLatin1Char('_');
    code += QLatin1Char('\n') + tab + QStringLiteral("\\end{transitiongraph}\n") + tab + QStringLiteral("\\caption{")
        + name + QStringLiteral("}\n") + tab + QStringLiteral("\\label{graph:") + reference
        + QStringLiteral("}\n\\end{figure}");
    return code;
}

} // namespace flaci
