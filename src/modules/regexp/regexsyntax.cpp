#include "regexsyntax.h"
#include "core/js.h"

#include <QRegularExpression>
#include <QSet>
#include <algorithm>

namespace flaci {

namespace {

class Parser {
public:
    explicit Parser(const QString &text) : m_text(text) {}

    RegexNode parse()
    {
        RegexNode result = alternation();
        if (m_position < m_text.size())
            fail();
        return result;
    }

private:
    [[noreturn]] void fail() const
    {
        throw Error(QStringLiteral("Invalid regular expression at position %1").arg(m_position + 1));
    }
    QChar peek(int offset = 0) const
    {
        const qsizetype index = m_position + offset;
        return index < m_text.size() ? m_text[index] : QChar();
    }
    bool atEnd() const { return m_position >= m_text.size(); }
    bool accept(char c)
    {
        if (atEnd() || peek() != QLatin1Char(c))
            return false;
        ++m_position;
        return true;
    }

    RegexNode alternation()
    {
        RegexNode node;
        node.kind = RegexNode::Alternation;
        do {
            node.children.append(sequence());
        } while (accept('|'));
        return node;
    }

    RegexNode sequence()
    {
        RegexNode node;
        while (!atEnd() && peek() != QLatin1Char('|') && peek() != QLatin1Char(')')) {
            RegexNode item = repeated(atom());
            // neighbouring characters are shown as one word
            if (item.kind == RegexNode::Literal && !node.children.isEmpty()
                && node.children.constLast().kind == RegexNode::Literal && !startsRepetition())
                node.children.last().text += item.text;
            else
                node.children.append(item);
        }
        return node;
    }

    bool startsRepetition() const
    {
        return !atEnd() && (QStringLiteral("*+?").contains(peek()) || quantifier().hasMatch());
    }
    QRegularExpressionMatch quantifier() const
    {
        static const QRegularExpression braces(QStringLiteral(R"(\{(\d+)(,(\d*))?\})"));
        return braces.match(m_text, m_position, QRegularExpression::NormalMatch,
                            QRegularExpression::AnchorAtOffsetMatchOption);
    }

    RegexNode repeated(const RegexNode &item)
    {
        RegexNode node;
        node.kind = RegexNode::Repeat;
        if (accept('*')) {
            node.minimum = 0;
            node.maximum = -1;
        } else if (accept('+')) {
            node.maximum = -1;
        } else if (accept('?')) {
            node.minimum = 0;
        } else if (const auto match = quantifier(); match.hasMatch()) {
            m_position += match.capturedLength();
            node.minimum = match.captured(1).toInt();
            node.maximum = !match.hasCaptured(2) ? node.minimum
                : match.captured(3).isEmpty()    ? -1
                                                 : match.captured(3).toInt();
            if (node.maximum >= 0 && node.maximum < node.minimum)
                fail();
        } else {
            return item;
        }
        accept('?'); // non-greedy: same language
        if (item.kind == RegexNode::LineStart || item.kind == RegexNode::LineEnd || startsRepetition())
            fail();
        node.children = {item};
        return node;
    }

    RegexNode atom()
    {
        RegexNode node;
        if (accept('(')) {
            node.kind = RegexNode::Group;
            if (accept('?')) {
                if (accept('='))
                    node.lookahead = RegexNode::Positive;
                else if (accept('!'))
                    node.lookahead = RegexNode::Negative;
                else if (!accept(':'))
                    fail();
            } else {
                node.number = ++m_groups;
            }
            node.children = {alternation()};
            if (!accept(')'))
                fail();
            return node;
        }
        if (accept('['))
            return set();
        if (accept('.')) {
            node.kind = RegexNode::Any;
            return node;
        }
        if (accept('^')) {
            node.kind = RegexNode::LineStart;
            return node;
        }
        if (accept('$')) {
            node.kind = RegexNode::LineEnd;
            return node;
        }
        if (startsRepetition())
            fail();
        return character(false);
    }

    RegexNode set()
    {
        RegexNode node;
        node.kind = RegexNode::Set;
        node.negated = accept('^');
        while (!accept(']')) {
            if (atEnd())
                fail();
            const RegexNode first = character(true);
            if (first.kind == RegexNode::Literal && peek() == QLatin1Char('-') && m_position + 1 < m_text.size()
                && peek(1) != QLatin1Char(']')) {
                ++m_position;
                const RegexNode last = character(true);
                if (last.kind == RegexNode::Literal) {
                    if (last.text < first.text)
                        fail();
                    RegexNode range;
                    range.kind = RegexNode::Range;
                    range.children = {first, last};
                    node.children.append(range);
                } else {
                    node.children += {first, literal(QStringLiteral("-")), last};
                }
                continue;
            }
            node.children.append(first);
        }
        return node;
    }

    static RegexNode literal(const QString &text)
    {
        RegexNode node;
        node.kind = RegexNode::Literal;
        node.text = text;
        return node;
    }

    /// A character, possibly escaped.
    RegexNode character(bool inSet)
    {
        if (!accept('\\'))
            return literal(m_text.at(m_position++));
        if (atEnd())
            fail();
        RegexNode node;
        const QChar c = m_text.at(m_position);
        if (!inSet && c >= QLatin1Char('1') && c <= QLatin1Char('9')) {
            node.kind = RegexNode::Reference;
            while (peek().isDigit())
                node.number = node.number * 10 + m_text.at(m_position++).digitValue();
            return node;
        }
        static const QRegularExpression coded(QStringLiteral("u[0-9A-Fa-f]{4}|x[0-9A-Fa-f]{2}|c[A-Za-z]"));
        const auto match = coded.match(m_text, m_position, QRegularExpression::NormalMatch,
                                       QRegularExpression::AnchorAtOffsetMatchOption);
        node.kind = RegexNode::Escape;
        if (match.hasMatch()) {
            node.text = match.captured();
            m_position += match.capturedLength();
            return node;
        }
        ++m_position;
        if (!QStringLiteral("wWdDsSbBnrtfv0").contains(c))
            return literal(c);
        node.text = c;
        return node;
    }

    QString m_text;
    qsizetype m_position = 0;
    int m_groups = 0;
};

// --- random words --------------------------------------------------------------------------------

QString escapedCharacters(const QString &escape)
{
    static const QString printable = [] {
        QString all;
        for (char c = 32; c < 127; ++c)
            all += QLatin1Char(c);
        return all;
    }();
    const auto filter = [](auto predicate) {
        QString result;
        for (QChar c : printable)
            if (predicate(c))
                result += c;
        return result;
    };
    const auto isWord = [](QChar c) { return c.isLetterOrNumber() || c == QLatin1Char('_'); };
    switch (escape[0].unicode()) {
    case 'w': return filter(isWord);
    case 'W': return filter([&](QChar c) { return !isWord(c); });
    case 'd': return filter([](QChar c) { return c.isDigit(); });
    case 'D': return filter([](QChar c) { return !c.isDigit(); });
    // Words are shown one per line, so only white space that stays on the line is used.
    case 's': return QStringLiteral(" \t");
    case 'S': return filter([](QChar c) { return c != QLatin1Char(' '); });
    case 'n': return QStringLiteral("\n");
    case 'r': return QStringLiteral("\r");
    case 't': return QStringLiteral("\t");
    case 'f': return QStringLiteral("\f");
    case 'v': return QStringLiteral("\v");
    case 'u':
    case 'x': return QString(QChar(char16_t(escape.mid(1).toUInt(nullptr, 16))));
    case 'c': return QString(QChar(char16_t(escape[1].unicode() % 32)));
    default: return {}; // \b and \B are positions
    }
}

QString setCharacters(const RegexNode &set)
{
    QString included;
    for (const RegexNode &item : set.children) {
        if (item.kind == RegexNode::Range) {
            for (int c = item.children[0].text[0].unicode(); c <= item.children[1].text[0].unicode(); ++c)
                included += QChar(char16_t(c));
        } else {
            included += item.kind == RegexNode::Escape ? escapedCharacters(item.text) : item.text;
        }
    }
    if (!set.negated)
        return included;
    QString result;
    for (char c = 32; c < 127; ++c)
        if (!included.contains(QLatin1Char(c)))
            result += QLatin1Char(c);
    return result;
}

QString pick(const QString &characters)
{
    return characters.isEmpty() ? QString() : QString(characters[js::randomInt(int(characters.size()))]);
}

QString generate(const RegexNode &node, int maximumRepeat, QMap<int, QString> &groups)
{
    switch (node.kind) {
    case RegexNode::Alternation:
        return generate(node.children[js::randomInt(int(node.children.size()))], maximumRepeat, groups);
    case RegexNode::Sequence: {
        QString result;
        for (const RegexNode &child : node.children)
            result += generate(child, maximumRepeat, groups);
        return result;
    }
    case RegexNode::Literal: return node.text;
    case RegexNode::Any: return QString(QChar(char16_t(32 + js::randomInt(95))));
    case RegexNode::Escape: return pick(escapedCharacters(node.text));
    case RegexNode::Reference: return groups.value(node.number);
    case RegexNode::Set: return pick(setCharacters(node));
    case RegexNode::Group: {
        if (node.lookahead != RegexNode::None)
            return {};
        const QString result = generate(node.children[0], maximumRepeat, groups);
        if (node.number > 0)
            groups.insert(node.number, result);
        return result;
    }
    case RegexNode::Repeat: {
        const int maximum = node.maximum < 0 ? node.minimum + maximumRepeat : node.maximum;
        QString result;
        for (int i = node.minimum + js::randomInt(maximum - node.minimum + 1); i > 0; --i)
            result += generate(node.children[0], maximumRepeat, groups);
        return result;
    }
    case RegexNode::Range:
    case RegexNode::LineStart:
    case RegexNode::LineEnd: break;
    }
    return {};
}

} // namespace

QRegularExpression lineMatcher(const QString &expression)
{
    // \uXXXX is JavaScript syntax; other escapes are matched to skip escaped backslashes
    static const QRegularExpression escape(QStringLiteral(R"(\\(?:u([0-9A-Fa-f]{4})|.))"));
    QString pattern;
    qsizetype position = 0;
    auto matches = escape.globalMatch(expression);
    while (matches.hasNext()) {
        const auto match = matches.next();
        pattern += expression.mid(position, match.capturedStart() - position);
        pattern += match.hasCaptured(1) ? QStringLiteral("\\x{%1}").arg(match.captured(1)) : match.captured();
        position = match.capturedEnd();
    }
    return QRegularExpression(QStringLiteral("^(?:%1)$").arg(pattern + expression.mid(position)));
}

RegexNode parseRegex(const QString &expression) { return Parser(expression).parse(); }

QString randomRegexWord(const RegexNode &expression, int maximumRepeat)
{
    QMap<int, QString> groups;
    return generate(expression, maximumRepeat, groups);
}

QStringList randomRegexWords(const RegexNode &expression, int count)
{
    constexpr int Tries = 50;
    QStringList words;
    for (int i = 0; i < Tries; ++i)
        words.append(randomRegexWord(expression));
    words.removeDuplicates();
    std::stable_sort(words.begin(), words.end(),
                     [](const QString &a, const QString &b) { return a.size() < b.size(); });
    return words.mid(0, count);
}

} // namespace flaci
