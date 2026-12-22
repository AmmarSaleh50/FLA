// State of an opened grammar without its user interface.
#pragma once
#include "core/grammar.h"
#include "derivation.h"

#include <optional>

namespace flaci::grammars {

class GrammarDocument {
public:
    static constexpr int MaxHistory = 50;
    static constexpr int MaxLastInputs = 10;

    /// `fallbackText` is used if the JSON contains no text (grammars written by other tools).
    void load(const QString &json, const QString &fallbackText = {});
    QString toJson() const;

    // --- grammar ---
    const QString &text() const { return m_text; }
    /// Parses the text. An invalid text is kept and described by parseError().
    void setText(const QString &text);
    const Grammar &grammar() const { return m_grammar; } ///< last valid grammar
    const QString &parseError() const { return m_parseError; }
    bool isValid() const { return m_parseError.isNull(); }
    void renameNonterminal(const QString &oldName, const QString &newName);

    // --- history of the text ---
    void addUndoStep();
    bool canUndo() const { return m_historyPosition > 0; }
    bool canRedo() const { return m_historyPosition + 1 < m_history.size(); }
    void undo();
    void redo();

    // --- derivation ---
    const QString &word() const { return m_word; }
    void setWord(const QString &word); ///< discards the trees of the previous word
    const QStringList &lastWords() const { return m_lastWords; }
    /// Derives the word. Returns false if there are too many trees and only one is available.
    /// Throws Error if the word cannot be derived.
    bool parseWord();
    bool hasTrees() const { return m_tree.has_value(); }
    int treeCount() const { return m_tooManyTrees ? 1 : int(m_trees.size()); }
    bool hasTooManyTrees() const { return m_tooManyTrees; }
    int treeIndex() const { return m_treeIndex; }
    void selectTree(int index);
    const TreeNode &tree() const { return *m_tree; } ///< laid out; only if hasTrees()

    void nextStep(); ///< behind the last step the whole tree is shown again
    bool isRightmost() const { return m_rightmost; }
    void setRightmost(bool rightmost);
    const QList<DerivationStep> &steps() const { return m_steps; }

private:
    void clearTrees();
    void refreshDerivation();

    QJsonObject m_other; ///< unknown fields of the file
    Grammar m_grammar;
    QString m_text;
    QString m_parseError;
    QStringList m_history;
    int m_historyPosition = 0;

    QString m_word;
    QStringList m_lastWords;
    QList<ParseTree> m_trees;
    std::optional<TreeNode> m_tree;
    int m_treeIndex = 0;
    bool m_tooManyTrees = false;
    bool m_rightmost = false;
    int m_step = -1; ///< number of applied rules, -1 shows all
    QList<DerivationStep> m_steps;
};

} // namespace flaci::grammars
