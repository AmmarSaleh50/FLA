// Table driven LR parser with the lexer of Jison generated parsers.
#pragma once
#include "js.h"

#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QRegularExpression>
#include <any>
#include <functional>

namespace flaci::lr {

struct Action {
    enum Type { None = 0, Shift = 1, Reduce = 2, Accept = 3, Goto = 4 };
    Type type = None;
    int target = 0;
    bool operator==(const Action &) const = default;
};

struct Tables {
    QHash<QString, int> symbols;
    QMap<int, QString> terminals;           ///< printable terminals by symbol id
    QList<std::pair<int, int>> productions; ///< (left hand side, length)
    QList<QMap<int, Action>> table;

    /// Reads tables in the notation Jison emits ("symbols_", "terminals_", "productions_", "table").
    static Tables fromJson(const QJsonObject &object);
};

struct LexerRule {
    QRegularExpression expression; ///< anchored
    int token = 0;                 ///< 0 skips the match
};

/// Anchors an ECMAScript expression the way the generated lexers do.
QRegularExpression anchored(const QString &expression);

/// Semantic values of the reduced symbols ($1, $2, …).
class Values {
public:
    Values(QList<std::any> &stack, int length) : m_stack(stack), m_base(stack.size() - length) {}
    std::any &operator[](int position) { return m_stack[m_base + position - 1]; } ///< 1-based
    template <typename T> T get(int position) { return std::any_cast<T>((*this)[position]); }
    QString text(int position) { return get<QString>(position); }

private:
    QList<std::any> &m_stack;
    qsizetype m_base;
};

/// Computes the value of a reduction. Setting `finished` ends the parse with that value.
using Reducer = std::function<std::any(int production, Values &values, bool &finished)>;

/// Parses `input`; throws Error with Jison's message on lexical and syntax errors.
std::any parse(const Tables &tables, const QList<LexerRule> &lexer, const QString &input, const Reducer &reducer);

} // namespace flaci::lr
