// Regular expressions (as typed by the user) to automata and grammars.
#pragma once
#include "automaton.h"

namespace flaci {

/// Thompson-like construction; throws Error for expressions outside the supported subset.
Automaton regexToNEA(const QString &expression);
/// Right hand side per operator, start symbol N0.
QString regexToGrammar(const QString &expression);

/// False if the expression contains back references.
bool isRegularExpressionRegular(const QString &expression);
/// Compares the minimal DEAs of both expressions.
bool areRegexEquivalent(const QString &first, const QString &second);

} // namespace flaci
