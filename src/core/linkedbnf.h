// Grammar with mutually referencing symbols (port of linkedBNF.js).
#pragma once
#include "grammar.h"

#include <memory>
#include <vector>

namespace flaci {

struct BnfItem;

struct Evaluation {
    QList<BnfItem *> seq;
    QString action;
    QList<BnfItem *> first;
};

struct BnfItem {
    QString name;
    bool nonterminal = false;
    QList<BnfItem *> usedBy;
    QList<Evaluation> evalTo;
    QList<BnfItem *> first;
    QList<BnfItem *> follow;
    bool canBeEpsilon = false;
    bool f1 = false;
    bool f2 = false;
};

class LinkedBnf {
public:
    /// `keepUnused` also links nonterminals not reachable from the start symbol.
    explicit LinkedBnf(const Grammar &grammar, bool keepUnused = false);

    Grammar unlink() const;
    LL1Result firstFollow();

    BnfItem *create(const QString &name, bool nonterminal);
    static bool containsSequence(const QList<Evaluation> &evaluations, const QList<BnfItem *> &sequence);

    BnfItem *start = nullptr;
    QList<BnfItem *> nonterminals;
    QList<BnfItem *> terminals;

private:
    void append(BnfItem *item, const Grammar &grammar);

    std::vector<std::unique_ptr<BnfItem>> m_items;
};

} // namespace flaci
