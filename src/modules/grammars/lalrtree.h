// Single derivation tree for words with too many trees.
#pragma once
#include "derivation.h"

namespace flaci::grammars {

/// Parses the word with an LALR(1) table, which decides for one tree. Throws Error if that way leads nowhere.
TreeNode lalrTree(const Grammar &grammar, const QString &word);

} // namespace flaci::grammars
