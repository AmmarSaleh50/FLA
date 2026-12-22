#include "grammar.h"
#include "linkedbnf.h"

#include <QHash>
#include <QSet>
#include <functional>
#include <map>
#include <memory>
#include <ranges>
#include <vector>

namespace flaci {

namespace {

int indexOfRule(const Grammar &g, const QString &name)
{
    for (const auto [i, rule] : std::views::enumerate(g.rules))
        if (rule.name == name)
            return i;
    return -1;
}

QStringList symbolNames(const Alternative &alternative)
{
    QStringList result;
    for (const Symbol &symbol : alternative.symbols)
        result.append(symbol.name);
    return result;
}

// --- steps of cleanupGrammar.js, all working in place ---

void removeNonterminal(Grammar &g, const QString &name, bool dropUsingRules)
{
    if (g.start == name && !dropUsingRules) {
        const int index = indexOfRule(g, name);
        if (index >= 0)
            g.rules[index].alternatives = {Alternative{}};
        return;
    }
    g.nonterminals.removeOne(name);
    if (const int index = indexOfRule(g, name); index >= 0)
        g.rules.removeAt(index);
    QStringList emptied;
    for (Rule &rule : g.rules) {
        for (qsizetype k = rule.alternatives.size() - 1; k >= 0; --k) {
            QList<Symbol> &symbols = rule.alternatives[k].symbols;
            if (symbols.isEmpty())
                continue;
            const bool used = symbols.removeIf([&](const Symbol &s) { return s.name == name; }) > 0;
            if (symbols.isEmpty() || (used && dropUsingRules))
                rule.alternatives.removeAt(k);
        }
        if (rule.alternatives.isEmpty())
            emptied.append(rule.name);
    }
    for (const QString &other : std::as_const(emptied))
        removeNonterminal(g, other, dropUsingRules);
}

void removeSelfEvaluating(Grammar &g)
{
    QStringList emptied;
    for (Rule &rule : g.rules) {
        rule.alternatives.removeIf([&](const Alternative &a) {
            return a.symbols.size() == 1 && a.symbols[0].name == rule.name;
        });
        if (rule.alternatives.isEmpty())
            emptied.append(rule.name);
    }
    for (const QString &name : std::as_const(emptied))
        removeNonterminal(g, name, true);
}

void removeEpsilonNonterminals(Grammar &g)
{
    while (true) {
        QStringList epsilonOnly;
        for (const Rule &rule : std::as_const(g.rules))
            if (std::all_of(rule.alternatives.cbegin(), rule.alternatives.cend(),
                            [](const Alternative &a) { return a.symbols.isEmpty(); }))
                epsilonOnly.append(rule.name);
        for (const QString &name : std::as_const(epsilonOnly))
            removeNonterminal(g, name, false);
        if (epsilonOnly.isEmpty() || (epsilonOnly.size() == 1 && epsilonOnly[0] == g.start))
            break;
    }
}

void removeEqualReplacements(Grammar &g)
{
    for (Rule &rule : g.rules) {
        if (rule.alternatives.size() < 2)
            continue;
        QSet<QStringList> known;
        rule.alternatives.removeIf([&known](const Alternative &alternative) {
            const qsizetype before = known.size();
            known.insert(symbolNames(alternative));
            return known.size() == before;
        });
    }
}

void removeEqualNonterminals(Grammar &g)
{
    const auto signature = [](const Rule &rule) {
        QStringList parts;
        for (const Alternative &alternative : rule.alternatives) {
            QString part;
            for (const Symbol &symbol : alternative.symbols)
                part += QLatin1Char(' ') + symbol.name;
            parts.append(part);
        }
        js::sort(parts);
        return parts.join(QLatin1Char('|'));
    };
    // The sum over the alternatives does not depend on their order and can be updated when a symbol changes.
    const auto hash = [](const Alternative &alternative) {
        size_t result = 1;
        for (const Symbol &symbol : alternative.symbols)
            result = qHash(symbol.name, result * 31);
        return result;
    };
    for (bool replaced = true; replaced;) {
        replaced = false;
        std::vector<size_t> hashes(size_t(g.rules.size()));
        QHash<QString, QList<Alternative *>> users; // alternatives containing the symbol
        QHash<const Alternative *, size_t> ruleOf;
        for (size_t i = 0; i < hashes.size(); ++i) {
            for (Alternative &alternative : g.rules[qsizetype(i)].alternatives) {
                hashes[i] += hash(alternative);
                ruleOf.insert(&alternative, i);
                for (const Symbol &symbol : std::as_const(alternative.symbols))
                    if (QList<Alternative *> &known = users[symbol.name]; known.isEmpty() || known.constLast() != &alternative)
                        known.append(&alternative);
            }
        }
        std::vector<bool> removed(hashes.size());
        for (size_t i = hashes.size(); i-- > 0;) {
            const Rule &rule = std::as_const(g.rules)[qsizetype(i)];
            for (size_t j = i; j-- > 0;) {
                const Rule &other = std::as_const(g.rules)[qsizetype(j)];
                if (hashes[i] != hashes[j] || signature(rule) != signature(other))
                    continue;
                const Symbol replacement{other.name, true};
                const QList<Alternative *> changed = users.take(rule.name);
                for (Alternative *alternative : changed) {
                    size_t &sum = hashes[ruleOf.value(alternative)];
                    sum -= hash(*alternative);
                    for (Symbol &symbol : alternative->symbols)
                        if (symbol.name == rule.name)
                            symbol = replacement;
                    sum += hash(*alternative);
                }
                if (rule.name != other.name)
                    users[other.name] += changed;
                g.nonterminals.removeOne(rule.name);
                removed[i] = true;
                replaced = true;
                break;
            }
        }
        if (replaced) {
            QList<Rule> rules;
            for (size_t i = 0; i < removed.size(); ++i)
                if (!removed[i])
                    rules.append(std::move(g.rules[qsizetype(i)]));
            g.rules = std::move(rules);
            removeEqualReplacements(g);
            removeSelfEvaluating(g);
        }
    }
}

void removeInfiniteNonterminals(Grammar &g)
{
    QSet<QString> productive(g.terminals.cbegin(), g.terminals.cend());
    const auto terminates = [&](const Alternative &a) {
        return std::all_of(a.symbols.cbegin(), a.symbols.cend(),
                           [&](const Symbol &s) { return productive.contains(s.name); });
    };
    for (bool changed = true; changed;) {
        changed = false;
        for (const Rule &rule : std::as_const(g.rules)) {
            if (!productive.contains(rule.name)
                && std::any_of(rule.alternatives.cbegin(), rule.alternatives.cend(), terminates)) {
                productive.insert(rule.name);
                changed = true;
            }
        }
    }
    for (Rule &rule : g.rules)
        rule.alternatives.removeIf([&](const Alternative &a) { return !terminates(a); });
    g.rules.removeIf([](const Rule &rule) { return rule.alternatives.isEmpty(); });
}

QSet<QString> toSet(const QStringList &list) { return {list.cbegin(), list.cend()}; }

/// `prefix` + name, extended by further "S"/"N" characters until it is unused.
QString uniqueName(const QString &prefix, const QString &name, const QSet<QString> &used)
{
    QString result = prefix + QLatin1Char('.') + name;
    while (used.contains(result))
        result.prepend(prefix);
    return result;
}

QString uniqueNumbered(const QString &prefix, int &counter, QSet<QString> &used)
{
    QString name;
    do {
        name = prefix + QString::number(++counter);
    } while (used.contains(name));
    used.insert(name);
    return name;
}

QSet<QString> allNames(const LinkedBnf &linked)
{
    QSet<QString> names;
    for (const BnfItem *item : linked.nonterminals)
        names.insert(item->name);
    for (const BnfItem *item : linked.terminals)
        names.insert(item->name);
    return names;
}

} // namespace

QString cleanupGrammar(const QString &text)
{
    Grammar g = LinkedBnf(parseBNF(text)).unlink();
    removeSelfEvaluating(g);
    removeEpsilonNonterminals(g);
    removeEqualReplacements(g);
    removeEqualNonterminals(g);
    removeInfiniteNonterminals(g);
    return bnfToText(g);
}

QString removeChainsGrammar(const QString &text)
{
    LinkedBnf linked(parseBNF(text));
    linked.firstFollow(); // determines which nonterminals can be epsilon

    QList<const BnfItem *> stack;
    std::function<bool(const BnfItem *, const BnfItem *)> canEvaluate = [&](const BnfItem *from, const BnfItem *to) {
        if (from == to)
            return true;
        if (stack.contains(from))
            return false;
        for (const Evaluation &evaluation : from->evalTo) {
            // None: no replacement so far, Weak: target found but may vanish, Strong: target required
            enum { None, Weak, Strong } state = None;
            for (const BnfItem *item : evaluation.seq) {
                if (!item->nonterminal) {
                    state = None;
                    break;
                }
                stack.append(from);
                const bool reaches = canEvaluate(item, to);
                stack.removeLast();
                if (!item->canBeEpsilon && !reaches) {
                    state = None;
                    break;
                }
                if (state == None) {
                    if (reaches)
                        state = item->canBeEpsilon ? Weak : Strong;
                } else if (state == Weak) {
                    if (reaches && !item->canBeEpsilon)
                        state = Strong;
                } else if (!item->canBeEpsilon) {
                    state = None;
                    break;
                }
            }
            if (state != None)
                return true;
        }
        return false;
    };

    struct Pair {
        BnfItem *item;
        QList<Evaluation> evaluations;
    };
    QList<Pair> pairs;
    for (BnfItem *a : std::as_const(linked.nonterminals))
        for (BnfItem *b : std::as_const(linked.nonterminals))
            if (canEvaluate(a, b))
                pairs.append({a, b->evalTo});
    for (BnfItem *item : std::as_const(linked.nonterminals)) {
        item->usedBy.clear();
        item->evalTo.clear();
    }
    for (const Pair &pair : std::as_const(pairs)) {
        for (const Evaluation &evaluation : pair.evaluations) {
            const bool chain = evaluation.seq.size() == 1 && evaluation.seq[0]->nonterminal;
            if (!chain && !LinkedBnf::containsSequence(pair.item->evalTo, evaluation.seq))
                pair.item->evalTo.append(evaluation);
        }
    }
    return bnfToText(LinkedBnf(linked.unlink()).unlink()); // relinking drops unreachable symbols
}

QString removeEpsilonGrammar(const QString &text)
{
    Grammar g = parseBNF(text);
    if (g.rules.isEmpty())
        throw Error(QStringLiteral("The grammar has no rules"));
    const auto usesStart = [&](const Alternative &alternative) {
        return symbolNames(alternative).contains(g.start);
    };
    if (g.nonterminals.size() <= 1
        && std::none_of(g.rules[0].alternatives.cbegin(), g.rules[0].alternatives.cend(), usesStart))
        return bnfToText(g);

    removeSelfEvaluating(g);
    removeEpsilonNonterminals(g);
    removeEqualReplacements(g);
    LinkedBnf linked(g);

    // `current` can no longer be epsilon: add the variants without it to all rules using it
    std::function<bool(BnfItem *, QList<BnfItem *> &)> appendDirect = [&](BnfItem *current, QList<BnfItem *> &stack) {
        if (stack.contains(current))
            return false;
        stack.append(current);
        bool startCanBeEpsilon = false;
        for (BnfItem *parent : std::as_const(current->usedBy)) {
            for (qsizetype j = 0; j < parent->evalTo.size(); ++j) { // grows while iterating
                for (qsizetype index = parent->evalTo[j].seq.indexOf(current); index >= 0;
                     index = parent->evalTo[j].seq.indexOf(current, index + 1)) {
                    Evaluation shorter{parent->evalTo[j].seq, QString(), {}};
                    shorter.seq.removeAt(index);
                    if (!shorter.seq.isEmpty()) {
                        if (!LinkedBnf::containsSequence(parent->evalTo, shorter.seq))
                            parent->evalTo.append(shorter);
                    } else if (current != parent) {
                        if (appendDirect(parent, stack))
                            startCanBeEpsilon = true;
                    }
                }
            }
        }
        stack.removeLast();
        return startCanBeEpsilon || current == linked.start;
    };
    QSet<BnfItem *> visited;
    std::function<bool(BnfItem *)> remove = [&](BnfItem *current) {
        if (visited.contains(current))
            return false;
        visited.insert(current);
        bool startCanBeEpsilon = false;
        for (qsizetype i = current->evalTo.size() - 1; i >= 0; --i) {
            if (current->evalTo[i].seq.isEmpty()) {
                current->evalTo.removeAt(i);
                QList<BnfItem *> stack;
                if (appendDirect(current, stack))
                    startCanBeEpsilon = true;
            } else {
                const QList<BnfItem *> sequence = current->evalTo[i].seq;
                for (BnfItem *item : sequence)
                    if (item->nonterminal && remove(item))
                        startCanBeEpsilon = true;
            }
        }
        return startCanBeEpsilon;
    };
    if (remove(linked.start))
        linked.start->evalTo.append(Evaluation{});
    return bnfToText(linked.unlink());
}

QString insertEpsilonGrammar(const QString &text)
{
    const QString withoutEpsilon = removeEpsilonGrammar(text);
    Grammar g = parseBNF(text);
    if (!withoutEpsilon.contains(QLatin1String("EPSILON"))) {
        const QString name = uniqueName(QStringLiteral("S"), g.start, toSet(g.nonterminals + g.terminals));
        g.nonterminals.prepend(name);
        g.rules.prepend(Rule{name, {Alternative{{Symbol{g.start, true}}, QString()}, Alternative{}}});
        g.start = name;
    }
    return bnfToText(g);
}

QString convertGrammarToCNF(const QString &text)
{
    const auto isCNF = [](const Grammar &g) {
        for (const Rule &rule : g.rules) {
            for (const Alternative &alternative : rule.alternatives) {
                const QList<Symbol> &s = alternative.symbols;
                if (s.isEmpty() && rule.name != g.start) return false;
                if (s.size() == 1 && s[0].nonterminal) return false;
                if (s.size() > 2) return false;
                if (s.size() == 2 && !(s[0].nonterminal && s[1].nonterminal)) return false;
            }
        }
        return true;
    };
    if (isCNF(parseBNF(text)))
        return text;

    Grammar g = parseBNF(removeChainsGrammar(cleanupGrammar(removeEpsilonGrammar(text))));
    removeEqualNonterminals(g);
    removeSelfEvaluating(g);
    removeEqualReplacements(g);
    LinkedBnf linked(g);
    QSet<QString> names = allNames(linked);

    // only a fresh start symbol may become epsilon
    int epsilon = -1;
    for (int i = 0; i < linked.start->evalTo.size() && epsilon < 0; ++i)
        if (linked.start->evalTo[i].seq.isEmpty())
            epsilon = i;
    if (epsilon >= 0 && linked.start->evalTo.size() != 1) {
        linked.start->evalTo.removeAt(epsilon);
        const QString name = uniqueName(QStringLiteral("S"), linked.start->name, names);
        names.insert(name);
        BnfItem *start = linked.create(name, true);
        start->evalTo = {Evaluation{{linked.start}, QString(), {}}, Evaluation{}};
        linked.start->usedBy.append(start);
        linked.nonterminals.prepend(start);
        linked.start = start;
    }

    // terminals in longer rules are replaced by nonterminals T1, T2, …
    int counter = 0;
    for (BnfItem *terminal : std::as_const(linked.terminals)) {
        BnfItem *replacement = nullptr;
        for (BnfItem *user : std::as_const(terminal->usedBy)) {
            for (Evaluation &evaluation : user->evalTo) {
                if (evaluation.seq.size() == 1)
                    continue;
                for (BnfItem *&item : evaluation.seq) {
                    if (item != terminal)
                        continue;
                    if (!replacement) {
                        replacement = linked.create(uniqueNumbered(QStringLiteral("T"), counter, names), true);
                        replacement->evalTo = {Evaluation{{terminal}, QString(), {}}};
                    }
                    item = replacement;
                }
            }
        }
        if (replacement)
            linked.nonterminals.append(replacement);
    }

    // sequences of more than two nonterminals are split
    const qsizetype until = linked.nonterminals.size();
    for (qsizetype i = epsilon >= 0 ? 1 : 0; i < until; ++i) {
        BnfItem *nt = linked.nonterminals[i];
        int number = 0;
        for (Evaluation &original : nt->evalTo) {
            Evaluation *evaluation = &original;
            while (evaluation->seq.size() > 2) {
                BnfItem *rest = linked.create(uniqueNumbered(nt->name + QLatin1Char('.'), number, names), true);
                rest->evalTo = {Evaluation{evaluation->seq.mid(1), QString(), {}}};
                evaluation->seq = {evaluation->seq[0], rest};
                linked.nonterminals.append(rest);
                evaluation = &rest->evalTo[0];
            }
        }
    }
    g = linked.unlink();
    removeEqualNonterminals(g);
    return bnfToText(g);
}

QString removeLeftRecursionGrammar(const QString &text)
{
    const QString withoutEpsilon = removeEpsilonGrammar(text);
    const QString source = js::replaceFirst(withoutEpsilon, QStringLiteral(" | EPSILON"), QString());
    LinkedBnf linked(parseBNF(removeChainsGrammar(source)));
    QSet<QString> names = allNames(linked);

    // Paull's algorithm
    const qsizetype count = linked.nonterminals.size();
    for (qsizetype i = 0; i < count; ++i) {
        BnfItem *xi = linked.nonterminals[i];
        for (qsizetype j = 0; j < i; ++j) {
            const BnfItem *xj = linked.nonterminals[j];
            for (qsizetype k = xi->evalTo.size() - 1; k >= 0; --k) {
                if (xi->evalTo[k].seq.value(0) != xj)
                    continue;
                const QList<BnfItem *> rest = xi->evalTo[k].seq.mid(1);
                for (const Evaluation &evaluation : xj->evalTo) {
                    const QList<BnfItem *> expanded = evaluation.seq + rest;
                    if (!LinkedBnf::containsSequence(xi->evalTo, expanded))
                        xi->evalTo.append(Evaluation{expanded, QString(), {}});
                }
                xi->evalTo.removeAt(k);
            }
        }
        BnfItem *tail = nullptr;
        for (qsizetype k = xi->evalTo.size() - 1; k >= 0; --k) {
            if (xi->evalTo[k].seq.value(0) != xi)
                continue;
            if (!tail) {
                const QString name = uniqueName(QStringLiteral("N"), xi->name, names);
                names.insert(name);
                tail = linked.create(name, true);
                tail->evalTo = {Evaluation{}};
                for (Evaluation &evaluation : xi->evalTo)
                    if (evaluation.seq.value(0) != xi)
                        evaluation.seq.append(tail);
                linked.nonterminals.append(tail);
            }
            const QList<BnfItem *> sequence = xi->evalTo[k].seq.mid(1) + QList<BnfItem *>{tail};
            if (!LinkedBnf::containsSequence(tail->evalTo, sequence))
                tail->evalTo.append(Evaluation{sequence, QString(), {}});
            xi->evalTo.removeAt(k);
        }
    }
    Grammar g = linked.unlink();
    if (source != withoutEpsilon) {
        const int index = indexOfRule(g, g.start);
        if (index >= 0)
            g.rules[index].alternatives.append(Alternative{});
    }
    return bnfToText(g);
}

QString leftFactorGrammar(const QString &text)
{
    Grammar g = parseBNF(text);
    removeEqualReplacements(g);
    QSet<QString> names = toSet(g.nonterminals + g.terminals);
    int counter = 0;

    using RulePtr = std::shared_ptr<Rule>;
    struct Group {
        RulePtr target;
        qsizetype start = 0;
        QList<int> indices;
    };
    QList<RulePtr> result;

    for (const Rule &source : std::as_const(g.rules)) {
        const QList<Alternative> &rhs = source.alternatives;
        auto rule = std::make_shared<Rule>(Rule{source.name, {}});
        result.append(rule);
        qsizetype longest = 0;
        for (const Alternative &alternative : rhs)
            longest = std::max(longest, alternative.symbols.size());
        if (longest == 0) {
            rule->alternatives.append(Alternative{});
            continue;
        }
        QList<Group> groups{Group{rule, 0, {}}};
        for (int i = 0; i < rhs.size(); ++i)
            groups[0].indices.append(i);

        for (qsizetype level = 0; level < longest; ++level) {
            QList<Group> next;
            for (const Group &group : std::as_const(groups)) {
                RulePtr created;
                // starts a new nonterminal for the common prefix of the group
                const auto split = [&](int index, bool withEpsilon) {
                    created = std::make_shared<Rule>(Rule{uniqueNumbered(QStringLiteral("F"), counter, names), {}});
                    if (withEpsilon)
                        created->alternatives.append(Alternative{});
                    Alternative prefix{rhs[index].symbols.mid(group.start, level - group.start), QString()};
                    prefix.symbols.append(Symbol{created->name, true});
                    group.target->alternatives.append(prefix);
                };
                QStringList keys;
                QHash<QString, QList<int>> byItem;
                for (int index : group.indices) {
                    if (rhs[index].symbols.size() <= level) {
                        if (level == 0)
                            group.target->alternatives.append(rhs[index]);
                        else
                            split(index, true);
                    } else {
                        const QString name = rhs[index].symbols[level].name;
                        if (!byItem.contains(name))
                            keys.append(name);
                        byItem[name].append(index);
                    }
                }
                QList<Group> subgroups;
                for (const QString &key : js::objectKeyOrder(keys)) {
                    const QList<int> indices = byItem.value(key);
                    if (indices.size() > 1) {
                        subgroups.append(Group{group.target, group.start, indices});
                    } else if (level == 0) {
                        group.target->alternatives.append(rhs[indices[0]]);
                    } else {
                        if (!created)
                            split(indices[0], false);
                        created->alternatives.append(Alternative{rhs[indices[0]].symbols.mid(level), QString()});
                    }
                }
                if (created)
                    result.append(created);
                for (Group subgroup : std::as_const(subgroups)) {
                    if (created) {
                        subgroup.target = created;
                        subgroup.start = level;
                    }
                    next.append(subgroup);
                }
            }
            groups = next;
        }
    }
    g.rules.clear();
    for (const RulePtr &rule : std::as_const(result))
        g.rules.append(*rule);
    return bnfToText(g);
}

RegularResult isGrammarRegular(const QString &text)
{
    const Grammar g = parseBNF(text);
    const auto fail = [](const Rule &rule, const Alternative &alternative) {
        RegularResult result;
        result.failedProduction = rule.name + QStringLiteral(" ->");
        for (const Symbol &symbol : alternative.symbols)
            result.failedProduction += QLatin1Char(' ') + symbol.name;
        return result;
    };
    int left = 0;
    int right = 0;
    for (const Rule &rule : g.rules) {
        for (const Alternative &alternative : rule.alternatives) {
            const QList<Symbol> &s = alternative.symbols;
            if (s.size() == 2 && s[0].nonterminal != s[1].nonterminal)
                ++(s[1].nonterminal ? right : left);
            else if (s.size() > 1)
                return fail(rule, alternative);
        }
    }
    const bool isRight = right >= left;
    for (const Rule &rule : g.rules) {
        for (const Alternative &alternative : rule.alternatives) {
            const QList<Symbol> &s = alternative.symbols;
            if ((s.size() == 2 && s[1].nonterminal != isRight) || (s.size() == 1 && s[0].nonterminal))
                return fail(rule, alternative);
        }
    }
    RegularResult result;
    result.regular = true;
    result.left = !isRight;
    return result;
}

QString leftRegularToRightRegular(const QString &text)
{
    const Grammar g = parseBNF(text);
    QStringList lines;
    const auto rule = [](const QString &lhs, const QString &rhs) { return lhs + QStringLiteral(" -> ") + rhs; };
    const QString epsilon = QStringLiteral("EPSILON");

    bool startOnRight = false;
    for (const Rule &r : g.rules)
        for (const Alternative &alternative : r.alternatives)
            startOnRight = startOnRight || symbolNames(alternative).contains(g.start);
    QString start = g.start;
    if (startOnRight) {
        start.clear();
        for (const QString &candidate : {QStringLiteral("$"), QStringLiteral("#"), QStringLiteral("§")}) {
            if (!g.terminals.contains(candidate) && !g.nonterminals.contains(candidate)) {
                start = candidate;
                break;
            }
        }
        if (start.isEmpty())
            throw Error(QStringLiteral("Special character for new start symbol is already in use."));
        lines.append(rule(g.start, epsilon));
    }
    for (const Rule &r : g.rules) {
        const bool isStart = r.name == start;
        for (const Alternative &alternative : r.alternatives) {
            const QList<Symbol> &s = alternative.symbols;
            if (s.size() == 2)
                lines.append(rule(s[0].name, isStart ? s[1].name : s[1].name + QLatin1Char(' ') + r.name));
            else if (s.size() == 1 && s[0].nonterminal)
                lines.append(rule(s[0].name, isStart ? epsilon : r.name));
            else if (s.size() == 1)
                lines.prepend(rule(start, isStart ? s[0].name : s[0].name + QLatin1Char(' ') + r.name));
            else
                lines.prepend(rule(start, isStart ? epsilon : r.name));
        }
    }
    return lines.join(QLatin1Char('\n')) + QLatin1Char('\n');
}

Automaton regularGrammarToNEA(const QString &text)
{
    const Grammar g = parseBNF(text);
    Automaton a;
    a.alphabet = g.terminals;
    QHash<QString, int> idOf;
    for (const Rule &rule : g.rules) {
        State state;
        state.id = int(a.states.size()) + 1;
        state.name = QStringLiteral("q%1").arg(state.id);
        state.start = rule.name == g.start;
        idOf.insert(rule.name, state.id);
        a.states.append(state);
    }
    int finalId = 0;
    const auto connect = [&a](int source, int target, const QString &label, bool merge) {
        State &state = a.states[source];
        if (merge) {
            for (Transition &transition : state.transitions) {
                if (transition.target == target) {
                    transition.labels.append(Label::plain(label));
                    return;
                }
            }
        }
        Transition transition;
        transition.source = state.id;
        transition.target = target;
        transition.labels.append(Label::plain(label));
        state.transitions.append(transition);
    };
    for (int i = 0; i < g.rules.size(); ++i) {
        for (const Alternative &alternative : g.rules[i].alternatives) {
            const QList<Symbol> &s = alternative.symbols;
            if (s.isEmpty()) {
                a.states[i].final = true;
            } else if (s.size() == 2) {
                connect(i, idOf.value(s[1].name, -1), s[0].name, true);
            } else if (s.size() == 1 && s[0].nonterminal) {
                connect(i, idOf.value(s[0].name, -1), QString(), false);
            } else if (s.size() == 1) {
                if (finalId == 0) {
                    State state;
                    state.id = finalId = int(a.states.size()) + 1;
                    state.name = QStringLiteral("q%1").arg(finalId);
                    state.final = true;
                    a.states.append(state);
                }
                connect(i, finalId, s[0].name, true);
            } else {
                throw Error(QStringLiteral("number of signs exceeds maximum"));
            }
        }
    }
    return a;
}

Automaton contextFreeGrammarToNKA(const QString &text)
{
    const Grammar g = parseBNF(text);
    const QStringList symbols = g.terminals + g.nonterminals;
    QString bottom;
    for (const QString &candidate : {QStringLiteral("$"), QStringLiteral("#"), QStringLiteral("§")}) {
        if (!symbols.contains(candidate)) {
            bottom = candidate;
            break;
        }
    }
    if (bottom.isEmpty())
        throw Error(QStringLiteral("Special character for initial stack symbol is already in use."));

    Automaton a;
    a.alphabet = g.terminals;
    a.stackAlphabet = QStringList{bottom} + symbols;
    for (int i = 1; i <= 3; ++i) {
        State state;
        state.id = i;
        state.name = QStringLiteral("q%1").arg(i - 1);
        state.start = i == 1;
        state.final = i == 3;
        a.states.append(state);
    }
    const auto transition = [](int source, int target, const QList<Label> &labels) {
        Transition t;
        t.source = source;
        t.target = target;
        t.labels = labels;
        return t;
    };
    a.states[0].transitions.append(transition(1, 2, {Label::stack(bottom, QString(), {g.start, bottom})}));
    a.states[1].transitions.append(transition(2, 3, {Label::stack(bottom, QString(), {})}));
    QList<Label> work;
    for (const QString &terminal : g.terminals)
        work.append(Label::stack(terminal, terminal, {}));
    for (const Rule &rule : g.rules)
        for (const Alternative &alternative : rule.alternatives)
            work.append(Label::stack(rule.name, QString(), symbolNames(alternative)));
    if (!work.isEmpty())
        a.states[1].transitions.append(transition(2, 2, work));
    return a;
}

} // namespace flaci
