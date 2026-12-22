// Context free grammars: BNF model, text notation and transformations.
#pragma once
#include "automaton.h"

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <optional>

namespace flaci {

struct Symbol {
    QString name;
    bool nonterminal = false;
    bool operator==(const Symbol &) const = default;
};

struct Alternative {
    QList<Symbol> symbols;
    QString action; ///< semantic action (JavaScript)
};

struct Rule {
    QString name;
    QList<Alternative> alternatives;
};

struct LexRule {
    QString expression;
    QString name;
};

struct Grammar {
    QList<Rule> rules;
    QStringList terminals;
    QStringList nonterminals;
    QString start;
    QList<LexRule> lex;

    QJsonArray rulesToJson() const;
    QJsonArray lexToJson() const;
    static QList<Rule> rulesFromJson(const QJsonArray &array);
    static QList<LexRule> lexFromJson(const QJsonArray &array);
};

/// Parses the textual notation "S -> a S b | EPSILON"; throws Error on syntax errors.
Grammar parseBNF(const QString &text);
QString bnfToText(const Grammar &grammar);

// --- analysis -----------------------------------------------------------------------------------

struct LL1Alternative {
    QList<Symbol> symbols;
    QStringList first;
};
struct LL1Rule {
    QString name;
    QList<LL1Alternative> alternatives;
    QStringList first;
    QStringList follow;
    bool f1 = false;
    bool f2 = false;
};
struct LL1Result {
    bool f1 = false; ///< first sets of all alternatives are disjoint
    bool f2 = false; ///< first and follow sets are disjoint where epsilon is possible
    QList<LL1Rule> rules;
};
LL1Result checkLL1(const Grammar &grammar);
bool isLL1(const Grammar &grammar);

struct RegularResult {
    bool regular = false;
    bool left = false;      ///< left linear (otherwise right linear)
    QString failedProduction;
};
RegularResult isGrammarRegular(const QString &grammar);

// --- transformations (text in, text out) --------------------------------------------------------

QString cleanupGrammar(const QString &grammar);
QString removeChainsGrammar(const QString &grammar);
QString removeEpsilonGrammar(const QString &grammar);
QString insertEpsilonGrammar(const QString &grammar);
QString convertGrammarToCNF(const QString &grammar);
QString removeLeftRecursionGrammar(const QString &grammar);
QString leftFactorGrammar(const QString &grammar);
QString leftRegularToRightRegular(const QString &grammar);

Automaton regularGrammarToNEA(const QString &grammar);
Automaton contextFreeGrammarToNKA(const QString &grammar);

/// Random word of the language as token list (empty if none was found or the word is empty).
QStringList randomWord(const QList<Rule> &rules);

} // namespace flaci
