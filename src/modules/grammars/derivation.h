// Derivation trees: layout, single steps and sentential forms (independent of the user interface).
#pragma once
#include "core/grammar.h"
#include "earley.h"

#include <QJsonObject>
#include <QPointF>
#include <QRectF>
#include <vector>

namespace flaci::grammars {

/// Splits the word into terminals like the scanner of the generated parser. Throws Error if a part of
/// the word is no terminal. Blanks are treated as non breaking spaces.
QStringList tokenize(const Grammar &grammar, const QString &word);

/// Node as shown on screen.
struct TreeNode {
    enum Kind { Terminal, Nonterminal, Epsilon };
    QString symbol; ///< empty for epsilon
    Kind kind = Terminal;
    bool visible = true;
    double left = 0;
    double top = 0;
    std::vector<TreeNode> children;

    static constexpr double Width = 100;
    static constexpr double Height = 20;
    QRectF rect() const { return {left, top, Width, Height}; }
    QPointF parentConnector() const { return {left + Width / 2, top}; }
    QPointF childrenConnector() const { return {left + Width / 2, top + Height}; }
};

TreeNode displayTree(const ParseTree &tree, const Grammar &grammar);
/// Tree built by the semantic actions of parseBNF(): {"Content": "S", "Nodes": […]}
TreeNode displayTree(const QJsonObject &tree, const Grammar &grammar);
void layoutTree(TreeNode &root);
QRectF treeBounds(const TreeNode &root);

struct DerivationStep {
    QList<Symbol> form;      ///< sentential form; empty means epsilon
    QString rule;            ///< nonterminal replaced next, empty in the last form
    QList<Symbol> expansion; ///< its replacement; empty means epsilon
};

/// Derives the word of the tree from left or from right. With step >= 0 only that many rules are
/// applied and the other nodes become invisible.
QList<DerivationStep> derive(TreeNode &root, const Grammar &grammar, bool rightmost, int step = -1);

} // namespace flaci::grammars
