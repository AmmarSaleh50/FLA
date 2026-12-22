// Scanner rules of parsers, matched with the results of JavaScript.
#pragma once
#include <QList>
#include <QString>
#include <QStringList>
#include <array>
#include <bitset>
#include <expected>
#include <memory>
#include <optional>
#include <vector>

namespace flaci {

/// Set of UTF-16 code units.
class CharacterSet {
public:
    void add(char16_t from, char16_t to);
    void add(const CharacterSet &other);
    [[nodiscard]] CharacterSet inverted() const;
    [[nodiscard]] bool contains(char16_t c) const
    {
        return c < 128 ? m_ascii[c] : m_beyond && beyond(c);
    }
    [[nodiscard]] const std::bitset<128> &ascii() const { return m_ascii; }

private:
    [[nodiscard]] bool beyond(char16_t c) const;

    struct Range {
        char16_t from, to;
    };
    QList<Range> m_ranges; ///< may overlap
    std::bitset<128> m_ascii;
    bool m_beyond = false; ///< contains characters from 128 on
};

/// Regular expression of JavaScript that only consists of characters, sets, groups, alternatives and repetitions.
class ScannerRule {
public:
    /// Nothing if the expression uses anything else.
    static std::optional<ScannerRule> compile(QStringView expression);

    enum class Failure { NoMatch, TooLong }; ///< TooLong: the calculation was given up
    /// End of the match at `start`, the one JavaScript finds.
    std::expected<qsizetype, Failure> match(QStringView text, qsizetype start) const;
    /// Characters below 128 a match can start with; all if the match can be empty.
    const std::bitset<128> &first() const { return m_first; }

    struct Node;

private:
    std::shared_ptr<const Node> m_root;
    std::bitset<128> m_first;
};

struct Token {
    qint32 symbol, start, end, line;
};

/// Scanner of a generated parser.
class Scanner {
public:
    /// `symbols` are the symbols of the rules, 0 for ignored texts. As in Jison the last rule must be the end of the
    /// text. Nothing if one of the rules cannot be compiled.
    static std::optional<Scanner> create(const QStringList &rules, const QList<int> &symbols);

    /// All tokens, ending with the symbol of the last rule and 1 ($end) or, at an unknown character, with -1.
    /// Nothing if the calculation is too long.
    std::optional<std::vector<Token>> scan(const QString &text) const;

private:
    std::vector<ScannerRule> m_rules;
    std::vector<int> m_symbols;
    std::array<std::vector<int>, 129> m_candidates; ///< rules by first character, the last list for all others
};

} // namespace flaci
