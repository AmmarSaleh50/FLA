// Enumerates words over an alphabet by length, then in the order of the alphabet.
#pragma once
#include <QList>
#include <QStringList>

namespace flaci {

using Word = QStringList; ///< the characters of a word

/// Describes which words belong to a language. Every filter is optional.
struct LanguageFilter {
    enum Kind { All, StartsWith, MaximumLength, Contains, SameAmount };
    Kind kind = All;
    QString first;   ///< StartsWith: the character; SameAmount: the first one
    QString second;  ///< SameAmount
    int length = 0;  ///< MaximumLength
    Word part;       ///< Contains
};

struct WordList {
    QList<Word> words;
    bool hasMore = false;
};

/// The first `count` words of the language, the shortest first.
WordList enumerateWords(const QStringList &alphabet, int count, const LanguageFilter &filter = {});

/// The `count` words following `word` in the enumeration of all words.
QList<Word> wordsAfter(const QStringList &alphabet, Word word, int count);

/// True if `a` comes before `b` in the enumeration.
bool wordLess(const QStringList &alphabet, const Word &a, const Word &b);

} // namespace flaci
