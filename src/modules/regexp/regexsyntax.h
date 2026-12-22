// Syntax tree of regular expressions, used for the railroad diagram and for random words.
#pragma once
#include <QList>
#include <QRegularExpression>
#include <QString>

namespace flaci {

struct RegexNode {
    enum Kind {
        Alternation, ///< children are sequences
        Sequence,
        Literal,     ///< text
        Any,         ///< .
        Escape,      ///< text = character after the backslash (or "u0041", "x41", "cA")
        Reference,   ///< back reference to group `number`
        Set,         ///< children are Literal, Escape or Range
        Range,       ///< children = first and last character
        Group,       ///< one child (Alternation); number = 0 if not capturing
        Repeat,      ///< one child, minimum, maximum (-1 = unlimited)
        LineStart,
        LineEnd,
    };
    enum Lookahead { None, Positive, Negative };

    Kind kind = Sequence;
    QString text;
    QList<RegexNode> children;
    bool negated = false;
    int number = 0;
    Lookahead lookahead = None;
    int minimum = 1;
    int maximum = 1;
};

/// Throws Error for invalid expressions.
RegexNode parseRegex(const QString &expression);

/// Matches whole lines like the original "^(re)$", without an extra group shifting back references.
QRegularExpression lineMatcher(const QString &expression);

/// Random word matching the expression; repetitions are limited to minimum + `maximumRepeat`.
QString randomRegexWord(const RegexNode &expression, int maximumRepeat = 6);
/// Up to `count` different words, the shortest of a larger sample.
QStringList randomRegexWords(const RegexNode &expression, int count = 5);

} // namespace flaci
