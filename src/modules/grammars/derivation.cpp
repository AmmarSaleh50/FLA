#include "derivation.h"

#include <QHash>
#include <QJsonArray>
#include <functional>

namespace flaci::grammars {

namespace {

constexpr QChar NoBreakSpace(0x00A0);
const QString EpsilonName = QStringLiteral("EPSILON");

/// \s of ECMAScript
bool isSpace(QChar c)
{
    return c.isSpace() || c == QChar(0xFEFF);
}

TreeNode::Kind kindOf(const QString &symbol, const Grammar &grammar)
{
    if (symbol.isEmpty() || symbol == EpsilonName)
        return TreeNode::Epsilon;
    return grammar.nonterminals.contains(symbol) ? TreeNode::Nonterminal : TreeNode::Terminal;
}

TreeNode makeNode(const QString &symbol, const Grammar &grammar)
{
    TreeNode node;
    node.kind = kindOf(symbol, grammar);
    node.symbol = node.kind == TreeNode::Epsilon ? QString() : symbol;
    return node;
}

} // namespace

QStringList tokenize(const Grammar &grammar, const QString &word)
{
    const QString input = QString(word).replace(QLatin1Char(' '), NoBreakSpace);
    const bool blanksAreTerminals = std::any_of(grammar.terminals.begin(), grammar.terminals.end(),
                                                [](const QString &name) { return name.contains(NoBreakSpace); });
    const auto isIgnored = [&](QChar c) {
        return blanksAreTerminals ? c == QLatin1Char('\t') || c == QLatin1Char('\r') || c == QLatin1Char('\n')
                                  : isSpace(c);
    };
    QStringList tokens;
    int line = 1;
    for (qsizetype position = 0; position < input.size();) {
        const auto terminal =
            std::find_if(grammar.terminals.begin(), grammar.terminals.end(), [&](const QString &name) {
                return name == QLatin1String("ASCII") ? !isSpace(input[position])
                                                      : QStringView(input).mid(position).startsWith(name);
            });
        if (terminal != grammar.terminals.end()) {
            if (*terminal == QLatin1String("EOF"))
                break; // reserved for the end of the input
            tokens.append(*terminal);
            position += *terminal == QLatin1String("ASCII") ? 1 : terminal->size();
        } else if (isIgnored(input[position])) {
            if (input[position] == QLatin1Char('\n'))
                ++line;
            ++position;
        } else {
            const auto oneLine = [](QString text) { return text.remove(QLatin1Char('\n')); };
            const QString before = (position > 20 ? QStringLiteral("...") : QString())
                + oneLine(input.left(position).right(20));
            throw Error(QStringLiteral("Lexical error on line %1. Unrecognized text.\n").arg(line) + before
                        + oneLine(input.mid(position, 20)) + QLatin1Char('\n')
                        + QString(before.size(), QLatin1Char('-')) + QLatin1Char('^'));
        }
    }
    return tokens;
}

TreeNode displayTree(const ParseTree &tree, const Grammar &grammar)
{
    TreeNode node = makeNode(tree->symbol, grammar);
    for (const ParseTree &child : tree->children)
        node.children.push_back(displayTree(child, grammar));
    return node;
}

TreeNode displayTree(const QJsonObject &tree, const Grammar &grammar)
{
    TreeNode node = makeNode(tree.value(QStringLiteral("Content")).toString(), grammar);
    const QJsonArray children = tree.value(QStringLiteral("Nodes")).toArray();
    for (const QJsonValue &child : children)
        node.children.push_back(displayTree(child.toObject(), grammar));
    return node;
}

// --- layout (JSTreeGraph.js, horizontal) --------------------------------------------------------------

namespace {

constexpr double MarginX = 30;
constexpr double MarginY = 30;

void moveRight(std::vector<TreeNode> &nodes, double distance)
{
    for (TreeNode &node : nodes) {
        node.left += distance;
        moveRight(node.children, distance);
    }
}

class TreeLayout {
public:
    explicit TreeLayout(TreeNode &root)
    {
        prepare(root, nullptr, 0);
        place(root, 0);
    }

private:
    /// Finds the left neighbour of every node on its level.
    void prepare(TreeNode &node, TreeNode *leftNeighbour, int level)
    {
        m_leftNeighbour.insert(&node, leftNeighbour);
        for (size_t i = 0; i < node.children.size(); ++i) {
            if (m_rightmost.size() <= size_t(level))
                m_rightmost.resize(size_t(level) + 1, nullptr);
            TreeNode *left = i > 0 ? &node.children[i - 1] : m_rightmost[size_t(level)];
            if (i + 1 == node.children.size())
                m_rightmost[size_t(level)] = &node.children[i];
            prepare(node.children[i], left, level + 1);
        }
    }

    void place(TreeNode &node, int level)
    {
        for (TreeNode &child : node.children)
            place(child, level + 1);
        const TreeNode *neighbour = m_leftNeighbour.value(&node);
        const double minimum = neighbour ? neighbour->left + TreeNode::Width + MarginX : 0;
        if (node.children.empty()) {
            node.left = minimum;
        } else {
            node.left = (node.children.front().left + node.children.back().left) / 2;
            if (neighbour && minimum > node.left) {
                moveRight(node.children, minimum - node.left);
                node.left = minimum;
            }
        }
        node.top = MarginY * level + TreeNode::Height * (level + 1);
    }

    QHash<const TreeNode *, TreeNode *> m_leftNeighbour;
    std::vector<TreeNode *> m_rightmost; ///< per level
};

} // namespace

void layoutTree(TreeNode &root) { TreeLayout layout(root); }

QRectF treeBounds(const TreeNode &root)
{
    QRectF bounds = root.rect();
    for (const TreeNode &child : root.children)
        bounds |= treeBounds(child);
    return bounds;
}

// --- derivation ---------------------------------------------------------------------------------------

namespace {

class Deriver {
public:
    Deriver(const Grammar &grammar, bool rightmost, int step)
        : m_grammar(grammar), m_rightmost(rightmost), m_step(step) {}

    QList<DerivationStep> run(TreeNode &root)
    {
        hide(root);
        m_form = {root.symbol};
        visit(root);
        m_steps.append({symbols(m_form), QString(), {}});
        return m_steps;
    }

private:
    static void hide(TreeNode &node)
    {
        node.visible = false;
        for (TreeNode &child : node.children)
            hide(child);
    }

    bool stopped() const { return m_step >= 0 && m_step <= m_steps.size(); }

    /// Epsilon nodes have no name and do not show up in a sentential form.
    QList<Symbol> symbols(const QStringList &form) const
    {
        QList<Symbol> result;
        for (const QString &name : form)
            if (!name.isEmpty())
                result.append({name, m_grammar.nonterminals.contains(name)});
        return result;
    }

    void visit(TreeNode &node)
    {
        node.visible = true; // siblings of an expanded node are shown, too
        if (stopped())
            return;
        if (!node.children.empty()) {
            QStringList expansion;
            for (const TreeNode &child : node.children)
                expansion.append(child.symbol);
            m_steps.append({symbols(m_form), node.symbol, symbols(expansion)});
            const qsizetype position = m_rightmost ? m_form.lastIndexOf(node.symbol) : m_form.indexOf(node.symbol);
            if (position >= 0)
                m_form = m_form.first(position) + expansion + m_form.sliced(position + 1);
        }
        if (m_rightmost) {
            for (auto child = node.children.rbegin(); child != node.children.rend(); ++child)
                visit(*child);
        } else {
            for (TreeNode &child : node.children)
                visit(child);
        }
    }

    const Grammar &m_grammar;
    const bool m_rightmost;
    const int m_step;
    QStringList m_form;
    QList<DerivationStep> m_steps;
};

} // namespace

QList<DerivationStep> derive(TreeNode &root, const Grammar &grammar, bool rightmost, int step)
{
    return Deriver(grammar, rightmost, step).run(root);
}

} // namespace flaci::grammars
