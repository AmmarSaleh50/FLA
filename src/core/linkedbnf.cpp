#include "linkedbnf.h"

#include <ranges>

namespace flaci {

namespace {

const QString EpsilonName = QStringLiteral("ɛ");
const QString EndName = QStringLiteral("$");
constexpr int IterationLimit = 10000;

/// Sorts by name and removes doubled items; false if there were any.
bool sortUnique(QList<BnfItem *> &items)
{
    std::stable_sort(items.begin(), items.end(),
                     [](const BnfItem *a, const BnfItem *b) { return a->name < b->name; });
    const qsizetype before = items.size();
    items.erase(std::unique(items.begin(), items.end()), items.end());
    return items.size() == before;
}

int indexOfName(const QList<BnfItem *> &items, const QString &name)
{
    for (const auto [i, item] : std::views::enumerate(items))
        if (item->name == name)
            return i;
    return -1;
}

QStringList names(const QList<BnfItem *> &items)
{
    QStringList result;
    for (const BnfItem *item : items)
        result.append(item->name);
    return result;
}

} // namespace

LinkedBnf::LinkedBnf(const Grammar &grammar, bool keepUnused)
{
    start = create(grammar.start, true);
    nonterminals.append(start);
    append(start, grammar);
    const auto find = [this](const QString &name) {
        const int index = indexOfName(nonterminals, name);
        return index < 0 ? nullptr : nonterminals[index];
    };
    if (keepUnused) {
        for (const Rule &rule : grammar.rules) {
            if (!find(rule.name)) {
                BnfItem *item = create(rule.name, true);
                nonterminals.append(item);
                append(item, grammar);
            }
        }
    }
    QList<BnfItem *> ordered;
    for (const Rule &rule : grammar.rules)
        if (BnfItem *item = find(rule.name))
            ordered.append(item);
    nonterminals = ordered;
}

BnfItem *LinkedBnf::create(const QString &name, bool nonterminal)
{
    m_items.push_back(std::make_unique<BnfItem>());
    BnfItem *item = m_items.back().get();
    item->name = name;
    item->nonterminal = nonterminal;
    return item;
}

void LinkedBnf::append(BnfItem *current, const Grammar &grammar)
{
    for (const Rule &rule : grammar.rules) {
        if (rule.name != current->name)
            continue;
        for (const Alternative &alternative : rule.alternatives) {
            const qsizetype index = current->evalTo.size();
            current->evalTo.append(Evaluation{{}, alternative.action, {}});
            for (const Symbol &symbol : alternative.symbols) {
                QList<BnfItem *> &known = symbol.nonterminal ? nonterminals : terminals;
                const int position = indexOfName(known, symbol.name);
                BnfItem *item = position < 0 ? create(symbol.name, symbol.nonterminal) : known[position];
                if (position < 0)
                    known.append(item);
                if (!item->usedBy.contains(current))
                    item->usedBy.append(current);
                current->evalTo[index].seq.append(item);
                if (symbol.nonterminal && position < 0)
                    append(item, grammar);
            }
        }
    }
}

Grammar LinkedBnf::unlink() const
{
    Grammar grammar;
    for (const BnfItem *item : nonterminals) {
        Rule rule{item->name, {}};
        for (const Evaluation &evaluation : item->evalTo) {
            Alternative alternative{{}, evaluation.action};
            for (const BnfItem *symbol : evaluation.seq)
                alternative.symbols.append({symbol->name, symbol->nonterminal});
            rule.alternatives.append(alternative);
        }
        grammar.rules.append(rule);
    }
    grammar.terminals = names(terminals);
    grammar.nonterminals = names(nonterminals);
    grammar.start = start->name;
    return grammar;
}

bool LinkedBnf::containsSequence(const QList<Evaluation> &evaluations, const QList<BnfItem *> &sequence)
{
    return std::any_of(evaluations.cbegin(), evaluations.cend(),
                       [&](const Evaluation &evaluation) { return evaluation.seq == sequence; });
}

LL1Result LinkedBnf::firstFollow()
{
    // nonterminals that can become epsilon
    for (bool changed = true; changed;) {
        changed = false;
        for (BnfItem *nt : std::as_const(nonterminals)) {
            if (nt->canBeEpsilon)
                continue;
            for (const Evaluation &evaluation : std::as_const(nt->evalTo)) {
                if (std::all_of(evaluation.seq.cbegin(), evaluation.seq.cend(),
                                [](const BnfItem *item) { return item->nonterminal && item->canBeEpsilon; })) {
                    nt->canBeEpsilon = changed = true;
                    break;
                }
            }
        }
    }

    // first sets, initially with nonterminals that are resolved afterwards
    for (BnfItem *nt : std::as_const(nonterminals)) {
        nt->first.clear();
        if (nt->canBeEpsilon)
            nt->first.append(create(EpsilonName, false));
        for (const Evaluation &evaluation : std::as_const(nt->evalTo)) {
            for (BnfItem *item : evaluation.seq) {
                if (item != nt)
                    nt->first.append(item);
                if (!item->canBeEpsilon)
                    break;
            }
        }
        sortUnique(nt->first);
    }
    const auto resolve = [this](QList<BnfItem *> BnfItem::*set, bool skipEpsilon) {
        int iterations = 0;
        for (bool changed = true; changed;) {
            if (++iterations > IterationLimit)
                throw Error(QStringLiteral("First and follow sets could not be determined"));
            changed = false;
            for (BnfItem *nt : std::as_const(nonterminals)) {
                QList<BnfItem *> &items = nt->*set;
                for (qsizetype j = items.size() - 1; j >= 0; --j) {
                    BnfItem *item = items[j];
                    if (!item->nonterminal)
                        continue;
                    items.removeAt(j);
                    const QList<BnfItem *> replacement = item->*set;
                    for (BnfItem *sub : replacement) {
                        if (sub != nt && !(skipEpsilon && sub->name == EpsilonName) && !items.contains(sub))
                            items.append(sub);
                        if (item->name != sub->name)
                            changed = true;
                    }
                }
                sortUnique(items);
            }
        }
    };
    resolve(&BnfItem::first, true);

    const auto firstOfSequence = [this](const QList<BnfItem *> &sequence, qsizetype from) {
        QList<BnfItem *> result{create(EpsilonName, false)};
        for (qsizetype k = from; k < sequence.size(); ++k) {
            const int epsilon = indexOfName(result, EpsilonName);
            if (epsilon < 0)
                break;
            result.removeAt(epsilon);
            if (sequence[k]->nonterminal)
                result += sequence[k]->first;
            else
                result.append(sequence[k]);
        }
        return result;
    };

    LL1Result result{true, true, {}};
    for (BnfItem *nt : std::as_const(nonterminals)) {
        QList<BnfItem *> all;
        for (Evaluation &evaluation : nt->evalTo) {
            evaluation.first = firstOfSequence(evaluation.seq, 0);
            sortUnique(evaluation.first);
            all += evaluation.first;
        }
        nt->f1 = sortUnique(all) && !all.isEmpty();
        result.f1 = result.f1 && nt->f1;
    }

    // follow sets
    for (BnfItem *nt : std::as_const(nonterminals)) {
        nt->follow.clear();
        if (nt == start)
            nt->follow.append(create(EndName, false));
        for (BnfItem *user : std::as_const(nt->usedBy)) {
            for (const Evaluation &evaluation : std::as_const(user->evalTo)) {
                for (qsizetype index = evaluation.seq.indexOf(nt); index >= 0;
                     index = evaluation.seq.indexOf(nt, index + 1)) {
                    QList<BnfItem *> following = firstOfSequence(evaluation.seq, index + 1);
                    const int epsilon = indexOfName(following, EpsilonName);
                    if (epsilon >= 0) {
                        following.removeAt(epsilon);
                        if (user != nt)
                            following.append(user);
                    }
                    nt->follow += following;
                }
            }
        }
        sortUnique(nt->follow);
    }
    resolve(&BnfItem::follow, false);

    for (BnfItem *nt : std::as_const(nonterminals)) {
        nt->f2 = true;
        if (indexOfName(nt->first, EpsilonName) >= 0) {
            QList<BnfItem *> all = nt->first + nt->follow;
            nt->f2 = sortUnique(all);
            result.f2 = result.f2 && nt->f2;
        }
        LL1Rule rule{nt->name, {}, names(nt->first), names(nt->follow), nt->f1, nt->f2};
        for (const Evaluation &evaluation : std::as_const(nt->evalTo)) {
            LL1Alternative alternative{{}, names(evaluation.first)};
            for (const BnfItem *item : evaluation.seq)
                alternative.symbols.append({item->name, item->nonterminal});
            rule.alternatives.append(alternative);
        }
        result.rules.append(rule);
    }
    return result;
}

LL1Result checkLL1(const Grammar &grammar) { return LinkedBnf(grammar, true).firstFollow(); }

bool isLL1(const Grammar &grammar)
{
    const LL1Result result = checkLL1(grammar);
    return result.f1 && result.f2;
}

} // namespace flaci
