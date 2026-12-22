#include "words.h"

#include <algorithm>
#include <cstdlib>

namespace flaci {

namespace {

/// Depth first search over the words of one length. Prefixes that cannot be completed are skipped,
/// so the effort depends on the number of words found and not on the size of the alphabet.
class Search {
public:
    Search(const QStringList &alphabet, const LanguageFilter &filter, qsizetype limit)
        : m_alphabet(alphabet), m_filter(filter), m_limit(limit) {}

    void run(int length)
    {
        m_word.clear();
        extend(length);
    }
    QList<Word> found;

private:
    bool full() const { return found.size() >= m_limit; }

    void extend(int remaining)
    {
        if (full() || !completable(remaining))
            return;
        if (remaining == 0) {
            found.append(m_word);
            return;
        }
        for (const QString &character : m_alphabet) {
            m_word.append(character);
            extend(remaining - 1);
            m_word.removeLast();
            if (full())
                return;
        }
    }

    bool completable(int remaining) const
    {
        switch (m_filter.kind) {
        case LanguageFilter::All:
        case LanguageFilter::MaximumLength:
            return true;
        case LanguageFilter::StartsWith:
            return m_word.isEmpty() ? remaining > 0 : m_word[0] == m_filter.first;
        case LanguageFilter::SameAmount: {
            if (m_filter.first == m_filter.second)
                return true;
            const auto difference = m_word.count(m_filter.first) - m_word.count(m_filter.second);
            return std::abs(difference) <= remaining;
        }
        case LanguageFilter::Contains: {
            // characters still needed after the longest suffix that begins the wanted part
            const qsizetype length = m_filter.part.size();
            for (qsizetype i = 0; i + length <= m_word.size(); ++i)
                if (m_word.mid(i, length) == m_filter.part)
                    return true;
            for (qsizetype known = std::min(length, m_word.size()); known >= 0; --known)
                if (m_word.mid(m_word.size() - known) == m_filter.part.mid(0, known))
                    return length - known <= remaining;
            return false;
        }
        }
        return true;
    }

    const QStringList &m_alphabet;
    const LanguageFilter &m_filter;
    qsizetype m_limit;
    Word m_word;
};

} // namespace

WordList enumerateWords(const QStringList &alphabet, int count, const LanguageFilter &filter)
{
    if (alphabet.isEmpty())
        return {};
    Search search(alphabet, filter, count + 1);
    const bool finite = filter.kind == LanguageFilter::MaximumLength;
    // all other languages are infinite if the characters of the filter belong to the alphabet
    const bool empty = (filter.kind == LanguageFilter::StartsWith && !alphabet.contains(filter.first))
        || (filter.kind == LanguageFilter::Contains
            && std::any_of(filter.part.cbegin(), filter.part.cend(),
                           [&](const QString &c) { return !alphabet.contains(c); }));
    if (empty)
        return {};
    for (int length = 0; search.found.size() <= count && (!finite || length <= filter.length); ++length)
        search.run(length);
    return {search.found.mid(0, count), search.found.size() > count};
}

QList<Word> wordsAfter(const QStringList &alphabet, Word word, int count)
{
    QList<Word> result;
    if (alphabet.isEmpty())
        return result;
    while (result.size() < count) {
        qsizetype position = word.size() - 1;
        for (; position >= 0; --position) {
            const qsizetype next = alphabet.indexOf(word[position]) + 1;
            if (next < alphabet.size()) {
                word[position] = alphabet[next];
                break;
            }
            word[position] = alphabet[0];
        }
        if (position < 0)
            word.prepend(alphabet[0]);
        result.append(word);
    }
    return result;
}

bool wordLess(const QStringList &alphabet, const Word &a, const Word &b)
{
    if (a.size() != b.size())
        return a.size() < b.size();
    for (qsizetype i = 0; i < a.size(); ++i)
        if (a[i] != b[i])
            return alphabet.indexOf(a[i]) < alphabet.indexOf(b[i]);
    return false;
}

} // namespace flaci
