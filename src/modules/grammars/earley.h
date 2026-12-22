// Earley parser returning all derivation trees (port of earley2.js, including the order of the trees).
#pragma once
#include "core/grammar.h"

#include <map>
#include <memory>
#include <vector>

namespace flaci::grammars {

/// Node of a derivation tree. Trees share equal subtrees.
struct ParseNode {
    QString symbol; ///< "EPSILON" for the empty word
    int left = 0;
    int right = 0;
    QList<std::shared_ptr<const ParseNode>> children;
};
using ParseTree = std::shared_ptr<const ParseNode>;

/// The word has infinitely many or more than EarleyParser::MaxTrees derivation trees.
class TooManyTrees : public Error {
public:
    TooManyTrees() : Error(QStringLiteral("Too many derivation trees")) {}
};

class EarleyParser {
public:
    static constexpr int MaxTrees = 20000;

    EarleyParser(const QList<Rule> &rules, const QStringList &tokens);
    ~EarleyParser();

    bool parse(); ///< true if the tokens can be derived from the first rule
    QList<ParseTree> trees() const; ///< after a successful parse(); throws TooManyTrees

private:
    struct State;
    struct Production {
        QStringList symbols;
        int id = 0; ///< equal right hand sides have the same id
    };

    Production production(const QStringList &symbols);
    bool add(std::unique_ptr<State> state, int column);
    bool predict(const State &state);
    bool scan(const State &state);
    bool complete(State &state);

    QStringList m_tokens;
    QHash<QString, QList<Production>> m_productions;
    QHash<QStringList, int> m_ids;
    std::vector<std::vector<std::unique_ptr<State>>> m_chart;
    int m_nextId = 0;
    const State *m_final = nullptr;
};

} // namespace flaci::grammars
