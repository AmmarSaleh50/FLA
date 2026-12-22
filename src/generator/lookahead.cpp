#include "lookahead.h"

#include <algorithm>

namespace flaci::generator {

int LookaheadGrammar::symbol(int state, const QString &name)
{
    const std::pair key{state, name};
    if (const auto it = m_index.constFind(key); it != m_index.constEnd())
        return *it;
    const int id = int(m_symbols.size());
    m_symbols.append({name, {}, {}, {}, false});
    m_index.insert(key, id);
    return id;
}

void LookaheadGrammar::addRule(int symbol, const QList<int> &handle)
{
    if (m_symbols[symbol].rules.isEmpty())
        m_nonterminals.append(symbol);
    m_symbols[symbol].rules.append(int(m_rules.size()));
    m_rules.append({symbol, handle, {}});
}

void LookaheadGrammar::compute()
{
    m_marks.fill(0, m_symbols.size());
    computeNullable();
    computeFirst();
    computeFollow();
}

/// Set.union of Jison: appends missing elements in reverse order, repetitions in `source` included.
void LookaheadGrammar::unite(QList<int> &target, const QList<int> &source)
{
    ++m_mark;
    for (int symbol : std::as_const(target))
        m_marks[symbol] = m_mark;
    for (qsizetype i = source.size() - 1; i >= 0; --i)
        if (m_marks[source[i]] != m_mark)
            target.append(source[i]);
}

bool LookaheadGrammar::nullable(const QList<int> &handle, qsizetype from) const
{
    return std::all_of(handle.begin() + from, handle.end(), [this](int s) { return m_symbols[s].nullable; });
}

QList<int> LookaheadGrammar::first(const QList<int> &handle, qsizetype from)
{
    QList<int> result;
    for (qsizetype i = from; i < handle.size(); ++i) {
        const Symbol &symbol = m_symbols[handle[i]];
        if (!symbol.rules.isEmpty())
            unite(result, symbol.first);
        else if (!result.contains(handle[i]))
            result.append(handle[i]);
        if (!symbol.nullable)
            break;
    }
    return result;
}

void LookaheadGrammar::computeNullable()
{
    for (bool changed = true; changed;) {
        changed = false;
        for (const Rule &rule : std::as_const(m_rules)) {
            if (!m_symbols[rule.symbol].nullable && nullable(rule.handle))
                changed = m_symbols[rule.symbol].nullable = true;
        }
    }
}

void LookaheadGrammar::computeFirst()
{
    for (bool changed = true; changed;) {
        changed = false;
        for (Rule &rule : m_rules) {
            const QList<int> firsts = first(rule.handle);
            if (firsts.size() != rule.first.size()) {
                rule.first = firsts;
                changed = true;
            }
        }
        for (int id : std::as_const(m_nonterminals)) {
            Symbol &symbol = m_symbols[id];
            QList<int> firsts;
            for (int rule : std::as_const(symbol.rules))
                unite(firsts, m_rules[rule].first);
            if (firsts.size() != symbol.first.size()) {
                symbol.first = firsts;
                changed = true;
            }
        }
    }
}

void LookaheadGrammar::computeFollow()
{
    for (bool changed = true; changed;) {
        changed = false;
        for (const Rule &rule : std::as_const(m_rules)) {
            for (qsizetype i = 0; i < rule.handle.size(); ++i) {
                if (m_symbols[rule.handle[i]].rules.isEmpty())
                    continue;
                QList<int> set = first(rule.handle, i + 1);
                if (nullable(rule.handle, i + 1))
                    set += m_symbols[rule.symbol].follow;
                QList<int> &follow = m_symbols[rule.handle[i]].follow;
                const qsizetype before = follow.size();
                unite(follow, set);
                changed = changed || follow.size() != before;
            }
        }
    }
}

} // namespace flaci::generator
