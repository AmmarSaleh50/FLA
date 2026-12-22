#include "scanner.h"

#include <algorithm>
#include <limits>
#include <ranges>
#include <utility>
#include <utility>

namespace flaci {

namespace {

constexpr int StepLimit = 1'000'000;
constexpr int DepthLimit = 2000;

struct Unsupported {};
struct TooLong {};

} // namespace

// --- characters -----------------------------------------------------------------------------------

void CharacterSet::add(char16_t from, char16_t to)
{
    m_ranges.append({from, to});
    for (unsigned c = from; c <= to && c < 128; ++c)
        m_ascii.set(c);
    m_beyond = m_beyond || to >= 128;
}

void CharacterSet::add(const CharacterSet &other)
{
    for (const Range &range : other.m_ranges)
        add(range.from, range.to);
}

CharacterSet CharacterSet::inverted() const
{
    QList<Range> ranges = m_ranges;
    std::ranges::sort(ranges, {}, &Range::from);
    CharacterSet result;
    unsigned next = 0;
    for (const Range &range : std::as_const(ranges)) {
        if (range.from > next)
            result.add(char16_t(next), char16_t(range.from - 1));
        next = std::max(next, unsigned(range.to) + 1);
    }
    if (next <= 0xffff)
        result.add(char16_t(next), 0xffff);
    return result;
}

bool CharacterSet::beyond(char16_t c) const
{
    return std::ranges::any_of(m_ranges, [c](const Range &range) { return c >= range.from && c <= range.to; });
}

// --- expressions ----------------------------------------------------------------------------------

struct ScannerRule::Node {
    enum Kind { Set, End, Sequence, Alternatives, Repeat } kind = Sequence;
    CharacterSet set;
    std::vector<Node> children;
    int minimum = 1, maximum = 1; ///< of Repeat, -1: unlimited
    bool greedy = true;

    bool canBeEmpty() const
    {
        switch (kind) {
        case Set: return false;
        case End: return true;
        case Sequence: return std::ranges::all_of(children, &Node::canBeEmpty);
        case Alternatives: return std::ranges::any_of(children, &Node::canBeEmpty);
        case Repeat: return minimum == 0 || children[0].canBeEmpty();
        }
        return true;
    }

    std::bitset<128> first() const
    {
        std::bitset<128> result;
        if (kind == Set)
            return set.ascii();
        for (const Node &child : children) {
            result |= child.first();
            if (kind == Sequence && !child.canBeEmpty())
                break;
        }
        return result;
    }
};

namespace {

using Node = ScannerRule::Node;

class Parser {
public:
    explicit Parser(QStringView source) : m_source(source) {}

    Node parse()
    {
        Node node = alternatives();
        if (m_at != m_source.size())
            throw Unsupported();
        return node;
    }

private:
    bool isNext(char16_t c) const { return m_at < m_source.size() && m_source[m_at].unicode() == c; }
    bool take(char16_t c)
    {
        if (!isNext(c))
            return false;
        ++m_at;
        return true;
    }
    char16_t next()
    {
        if (m_at >= m_source.size())
            throw Unsupported();
        return m_source[m_at++].unicode();
    }

    Node alternatives()
    {
        Node node;
        node.kind = Node::Alternatives;
        do {
            node.children.push_back(sequence());
        } while (take(u'|'));
        return node.children.size() == 1 ? Node(node.children[0]) : node;
    }

    Node sequence()
    {
        Node node;
        while (m_at < m_source.size() && !isNext(u'|') && !isNext(u')'))
            node.children.push_back(repeated(term()));
        return node.children.size() == 1 ? Node(node.children[0]) : node;
    }

    Node repeated(Node term)
    {
        int minimum = 0, maximum = -1;
        if (take(u'?')) {
            maximum = 1;
        } else if (take(u'+')) {
            minimum = 1;
        } else if (take(u'{')) {
            minimum = maximum = number();
            if (take(u','))
                maximum = isNext(u'}') ? -1 : number();
            if (!take(u'}') || (maximum >= 0 && maximum < minimum))
                throw Unsupported();
        } else if (!take(u'*')) {
            return term;
        }
        if (term.canBeEmpty()) // JavaScript has special rules for repetitions of nothing
            throw Unsupported();
        Node node;
        node.kind = Node::Repeat;
        node.minimum = minimum;
        node.maximum = maximum;
        node.greedy = !take(u'?');
        node.children.push_back(std::move(term));
        return node;
    }

    int number()
    {
        int value = 0, digits = 0;
        for (; m_at < m_source.size() && m_source[m_at] >= u'0' && m_source[m_at] <= u'9'; ++m_at, ++digits)
            value = value * 10 + (m_source[m_at].unicode() - u'0');
        if (digits == 0 || digits > 4)
            throw Unsupported();
        return value;
    }

    Node term()
    {
        const char16_t c = next();
        Node node;
        node.kind = Node::Set;
        switch (c) {
        case u'(':
            if (take(u'?') && !take(u':'))
                throw Unsupported();
            node = alternatives();
            if (!take(u')'))
                throw Unsupported();
            break;
        case u'$': node.kind = Node::End; break;
        case u'^': case u'*': case u'+': case u'?': case u'{': case u'}': case u']': throw Unsupported();
        case u'.': {
            CharacterSet lineEnds;
            for (const char16_t end : {u'\n', u'\r', u'\u2028', u'\u2029'})
                lineEnds.add(end, end);
            node.set = lineEnds.inverted();
            break;
        }
        case u'[': node.set = set(); break;
        case u'\\': escape(node.set); break;
        default: node.set.add(c, c);
        }
        return node;
    }

    /// Adds a character, which is returned, or a class of characters.
    std::optional<char16_t> escape(CharacterSet &set)
    {
        char16_t c = next();
        CharacterSet characters;
        switch (c) {
        case u'd': case u'D': characters.add(u'0', u'9'); break;
        case u'w': case u'W':
            characters.add(u'0', u'9');
            characters.add(u'A', u'Z');
            characters.add(u'a', u'z');
            characters.add(u'_', u'_');
            break;
        case u's': case u'S': {
            static constexpr std::pair<char16_t, char16_t> spaces[] = {
                {0x09, 0x0d}, {0x20, 0x20}, {0xa0, 0xa0}, {0x1680, 0x1680}, {0x2000, 0x200a}, {0x2028, 0x2029},
                {0x202f, 0x202f}, {0x205f, 0x205f}, {0x3000, 0x3000}, {0xfeff, 0xfeff}};
            for (const auto &[from, to] : spaces)
                characters.add(from, to);
            break;
        }
        default: {
            static constexpr std::pair<char16_t, char16_t> controls[] = {
                {u't', u'\t'}, {u'n', u'\n'}, {u'v', u'\v'}, {u'f', u'\f'}, {u'r', u'\r'}};
            const auto control = std::ranges::find(controls, c, &std::pair<char16_t, char16_t>::first);
            if (control != std::end(controls))
                c = control->second;
            else if (c >= 128 || QChar(c).isLetterOrNumber()) // \b, \x41, \1, …
                throw Unsupported();
            set.add(c, c);
            return c;
        }
        }
        set.add(c == u'D' || c == u'W' || c == u'S' ? characters.inverted() : characters);
        return std::nullopt;
    }

    CharacterSet set()
    {
        const bool inverted = take(u'^');
        CharacterSet result;
        const auto element = [&]() -> std::optional<char16_t> {
            const char16_t c = next();
            if (c == u'\\')
                return escape(result);
            result.add(c, c);
            return c;
        };
        while (!take(u']')) {
            const std::optional<char16_t> from = element();
            if (!isNext(u'-') || m_source.mid(m_at + 1).startsWith(u']'))
                continue;
            ++m_at;
            const std::optional<char16_t> to = element();
            if (!from || !to || *from > *to)
                throw Unsupported();
            result.add(*from, *to);
        }
        return inverted ? result.inverted() : result;
    }

    QStringView m_source;
    qsizetype m_at = 0;
};

/// Tries the possibilities in the order of JavaScript.
class Matcher {
public:
    explicit Matcher(QStringView text) : m_text(text) {}

    /// What follows the current part of the expression.
    struct Rest {
        const Node *node; ///< Sequence or Repeat
        size_t index;     ///< next child of the sequence or number of repetitions so far
        const Rest *rest;
    };

    qsizetype match(const Node &node, qsizetype at, const Rest *rest)
    {
        const Depth depth(*this);
        switch (node.kind) {
        case Node::Set:
            return at < m_text.size() && node.set.contains(m_text[at].unicode()) ? proceed(at + 1, rest) : -1;
        case Node::End: return at == m_text.size() ? proceed(at, rest) : -1;
        case Node::Sequence: return sequence(node, 0, at, rest);
        case Node::Alternatives:
            for (const Node &child : node.children)
                if (const qsizetype end = match(child, at, rest); end >= 0)
                    return end;
            return -1;
        case Node::Repeat:
            return node.children[0].kind == Node::Set ? repeatSet(node, at, rest) : repeat(node, 0, at, rest);
        }
        std::unreachable();
    }

private:
    struct Depth {
        explicit Depth(Matcher &matcher) : m_matcher(matcher)
        {
            if (++m_matcher.m_steps > StepLimit || ++m_matcher.m_depth > DepthLimit)
                throw TooLong();
        }
        ~Depth() { --m_matcher.m_depth; }
        Matcher &m_matcher;
    };

    qsizetype proceed(qsizetype at, const Rest *rest)
    {
        if (!rest)
            return at;
        return rest->node->kind == Node::Sequence ? sequence(*rest->node, rest->index, at, rest->rest)
                                                  : repeat(*rest->node, rest->index, at, rest->rest);
    }

    qsizetype sequence(const Node &node, size_t index, qsizetype at, const Rest *rest)
    {
        // simple parts need no recursion
        for (; index < node.children.size() && node.children[index].kind == Node::Set; ++index, ++at)
            if (at >= m_text.size() || !node.children[index].set.contains(m_text[at].unicode()))
                return -1;
        if (index == node.children.size())
            return proceed(at, rest);
        const Rest following{&node, index + 1, rest};
        return match(node.children[index], at, index + 1 == node.children.size() ? rest : &following);
    }

    qsizetype repeatSet(const Node &node, qsizetype at, const Rest *rest)
    {
        const CharacterSet &set = node.children[0].set;
        const qsizetype limit = node.maximum < 0 ? m_text.size() : std::min(m_text.size(), at + node.maximum);
        const qsizetype least = at + node.minimum;
        qsizetype end = at;
        const qsizetype wanted = node.greedy ? limit : std::min(limit, least);
        while (end < wanted && set.contains(m_text[end].unicode()))
            ++end;
        if (end < least)
            return -1;
        if (node.greedy) {
            if (!rest)
                return end;
            for (; end >= least; --end)
                if (const qsizetype result = proceed(end, rest); result >= 0)
                    return result;
            return -1;
        }
        while (true) {
            if (const qsizetype result = proceed(end, rest); result >= 0)
                return result;
            if (end >= limit || !set.contains(m_text[end].unicode()))
                return -1;
            ++end;
            if (++m_steps > StepLimit)
                throw TooLong();
        }
    }

    qsizetype repeat(const Node &node, size_t count, qsizetype at, const Rest *rest)
    {
        const Depth depth(*this);
        const Rest again{&node, count + 1, rest};
        const auto more = [&] {
            return node.maximum >= 0 && count >= size_t(node.maximum) ? -1 : match(node.children[0], at, &again);
        };
        if (count < size_t(node.minimum))
            return more();
        if (!node.greedy) {
            const qsizetype end = proceed(at, rest);
            return end >= 0 ? end : more();
        }
        const qsizetype end = more();
        return end >= 0 ? end : proceed(at, rest);
    }

    QStringView m_text;
    int m_steps = 0;
    int m_depth = 0;
};

} // namespace

std::optional<ScannerRule> ScannerRule::compile(QStringView expression)
{
    try {
        ScannerRule rule;
        auto root = std::make_shared<Node>(Parser(expression).parse());
        rule.m_first = root->first();
        if (root->canBeEmpty())
            rule.m_first.set();
        rule.m_root = std::move(root);
        return rule;
    } catch (const Unsupported &) {
        return std::nullopt;
    }
}

std::expected<qsizetype, ScannerRule::Failure> ScannerRule::match(QStringView text, qsizetype start) const
{
    try {
        const qsizetype end = Matcher(text).match(*m_root, start, nullptr);
        if (end < 0)
            return std::unexpected(Failure::NoMatch);
        return end;
    } catch (const TooLong &) {
        return std::unexpected(Failure::TooLong);
    }
}

// --- texts ----------------------------------------------------------------------------------------

std::optional<Scanner> Scanner::create(const QStringList &rules, const QList<int> &symbols)
{
    if (rules.isEmpty() || rules.size() != symbols.size() || rules.constLast() != QLatin1String("^($)")
        || symbols.constLast() == 0)
        return std::nullopt;
    Scanner scanner;
    for (const QString &rule : rules) {
        const std::optional<ScannerRule> compiled =
            rule.startsWith(u'^') ? ScannerRule::compile(QStringView(rule).mid(1)) : std::nullopt;
        if (!compiled)
            return std::nullopt;
        scanner.m_rules.push_back(*compiled);
    }
    scanner.m_symbols.assign(symbols.cbegin(), symbols.cend());
    for (const auto [c, candidates] : std::views::enumerate(scanner.m_candidates))
        for (size_t i = 0; i + 1 < scanner.m_rules.size(); ++i)
            if (c == 128 || scanner.m_rules[i].first()[size_t(c)])
                candidates.push_back(int(i));
    return scanner;
}

std::optional<std::vector<Token>> Scanner::scan(const QString &text) const
{
    if (text.size() > std::numeric_limits<qint32>::max() / 2)
        return std::nullopt;
    std::vector<Token> tokens;
    const qint32 length = qint32(text.size());
    qint32 line = 0;
    for (qint32 at = 0; at < length;) {
        int found = -1;
        qsizetype end = 0;
        for (const int i : m_candidates[std::min<size_t>(text[at].unicode(), 128)]) {
            const auto match = m_rules[size_t(i)].match(text, at);
            if (!match && match.error() == ScannerRule::Failure::TooLong)
                return std::nullopt;
            if (match && *match > at) {
                found = i;
                end = *match;
                break;
            }
        }
        if (found < 0) {
            tokens.push_back({-1, at, at, line});
            return tokens;
        }
        line += qint32(QStringView(text).mid(at, end - at).count(u'\n'));
        if (m_symbols[size_t(found)] != 0)
            tokens.push_back({m_symbols[size_t(found)], at, qint32(end), line});
        at = qint32(end);
    }
    tokens.push_back({m_symbols.back(), length, length, line});
    tokens.push_back({1, length, length, line});
    return tokens;
}

} // namespace flaci
