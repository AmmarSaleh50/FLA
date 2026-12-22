// Lookahead sets of an LALR(1) automaton, computed like in Jison.
#pragma once
#include <QHash>
#include <QList>
#include <QString>
#include <utility>

namespace flaci::generator {

/// Grammar whose symbols are transitions (state, symbol); its FOLLOW sets are the LALR lookaheads.
///
/// Sets are lists because their order determines the order of the conflict messages.
class LookaheadGrammar {
public:
    int symbol(int state, const QString &name);
    /// Adds the production `symbol -> handle`.
    void addRule(int symbol, const QList<int> &handle);
    void compute();

    const QString &name(int symbol) const { return m_symbols[symbol].name; } ///< without the state
    const QList<int> &follow(int symbol) const { return m_symbols[symbol].follow; }

private:
    struct Rule {
        int symbol = 0;
        QList<int> handle;
        QList<int> first;
    };
    struct Symbol {
        QString name;
        QList<int> rules; ///< empty for terminals
        QList<int> first;
        QList<int> follow;
        bool nullable = false;
    };

    void computeNullable();
    void computeFirst();
    void computeFollow();
    bool nullable(const QList<int> &handle, qsizetype from = 0) const;
    QList<int> first(const QList<int> &handle, qsizetype from = 0);
    void unite(QList<int> &target, const QList<int> &source);

    QHash<std::pair<int, QString>, int> m_index;
    QList<Symbol> m_symbols;
    QList<Rule> m_rules;
    QList<int> m_nonterminals; ///< in the order of their first rule
    QList<int> m_marks;        ///< membership marks used by unite()
    int m_mark = 0;
};

} // namespace flaci::generator
