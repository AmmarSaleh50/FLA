// Single derivation tree for words with too many trees.
#pragma once
#include "derivation.h"

namespace flaci::grammars {

/// Parses the word with a generated LALR(1) parser, which resolves ambiguities. Throws Error.
TreeNode lalrTree(const Grammar &grammar, const QString &word);

} // namespace flaci::grammars
