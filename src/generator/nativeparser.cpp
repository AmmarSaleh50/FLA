#include "nativeparser.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <array>
#include <vector>

namespace flaci::generator {

namespace {

constexpr qsizetype MaximumSteps = 20'000'000;
constexpr int MaximumCells = 20'000'000;
constexpr int StepsWithoutToken = 100'000; ///< grammars like "A -> A" can reduce forever

struct Cell {
    enum Kind : int { None, Shift, Reduce, Accept, Goto } kind = None;
    int target = 0;
};

struct Production {
    int symbol = 0;
    int length = 0;
    int copied = 0; ///< n if the action is "$$ = $n;"
};

/// Expressions of "/…/,/…/"
std::optional<QStringList> separateRules(QStringView text)
{
    QStringList result;
    for (qsizetype at = 0; at < text.size();) {
        if (text[at] != u'/')
            return std::nullopt;
        const qsizetype start = ++at;
        for (bool inSet = false; at < text.size() && (inSet || text[at] != u'/'); ++at) {
            if (text[at] == u'\\')
                ++at;
            else if (text[at] == u'[')
                inSet = true;
            else if (text[at] == u']')
                inSet = false;
        }
        if (at >= text.size())
            return std::nullopt;
        result.append(text.mid(start, at - start).toString());
        ++at;
        if (at < text.size() && text[at++] != u',') // options
            return std::nullopt;
    }
    return result;
}

/// Symbols returned by the actions of the scanner, 0 for ignored texts.
std::optional<QList<int>> returnedSymbols(QStringView actions)
{
    static const QRegularExpression action(QStringLiteral(R"(\Gcase (\d+):(?:return (\d+);)?\nbreak;\n)"));
    const QLatin1String head("\nswitch(arguments[2]) {\n");
    if (!actions.startsWith(head))
        return std::nullopt;
    QList<int> result;
    qsizetype at = head.size();
    while (true) {
        const QRegularExpressionMatch match = action.matchView(actions, at);
        if (!match.hasMatch() || match.capturedView(1).toInt() != result.size())
            break;
        result.append(match.capturedView(2).toInt());
        at = match.capturedEnd();
    }
    if (actions.mid(at) != QLatin1String("}"))
        return std::nullopt;
    return result;
}

void findCopies(QStringView actions, std::vector<Production> &productions)
{
    if (actions.count(QLatin1String("switch")) != 1) // cases written by the user look the same
        return;
    static const QRegularExpression copy(QStringLiteral(
        R"(\ncase (\d{1,6}):this\.\$ = \$\$\[\$0-(\d{1,4})\+(\d{1,4})-1\];(?=\nbreak;\n))"));
    for (auto it = copy.globalMatchView(actions); it.hasNext();) {
        const QRegularExpressionMatch match = it.next();
        const size_t number = match.capturedView(1).toUInt();
        const int length = match.capturedView(2).toInt(), index = match.capturedView(3).toInt();
        if (number < productions.size() && productions[number].length == length && index >= 1 && index <= length)
            productions[number].copied = index;
    }
}

} // namespace

struct NativeParser::Data {
    std::vector<Production> productions;
    std::vector<Cell> cells;
    int symbols = 0; ///< cells of a state
    int states = 0;
    Scanner scanner;

    Cell cell(int state, int symbol) const
    {
        return symbol >= 0 && symbol < symbols ? cells[size_t(state) * size_t(symbols) + size_t(symbol)] : Cell();
    }
};

std::optional<NativeParser> NativeParser::create(QStringView table, QStringView productions, QStringView parserActions,
                                                 QStringView scannerActions, QStringView scannerRules)
{
    const std::optional<QStringList> rules = separateRules(scannerRules);
    const std::optional<QList<int>> symbols = returnedSymbols(scannerActions);
    if (!rules || !symbols)
        return std::nullopt;
    std::optional<Scanner> scanner = Scanner::create(*rules, *symbols);
    if (!scanner)
        return std::nullopt;
    auto data = std::make_shared<Data>();
    data->scanner = std::move(*scanner);

    const QJsonArray productionList = QJsonDocument::fromJson(productions.toUtf8()).array();
    for (const QJsonValue &value : productionList) // the first one is just 0
        data->productions.push_back({value.toArray().at(0).toInt(-1), value.toArray().at(1).toInt(-1)});
    findCopies(parserActions, data->productions);

    const QJsonArray rows = QJsonDocument::fromJson(table.toUtf8()).array();
    for (const Production &production : data->productions)
        data->symbols = std::max(data->symbols, production.symbol + 1);
    for (const QJsonValue &row : rows)
        for (const QString &key : row.toObject().keys())
            data->symbols = std::max(data->symbols, key.toInt() + 1);
    data->states = int(rows.size());
    if (rows.isEmpty() || qint64(data->states) * data->symbols > MaximumCells)
        return std::nullopt;
    data->cells.resize(size_t(data->states) * size_t(data->symbols));
    for (int state = 0; state < data->states; ++state) {
        const QJsonObject row = rows[state].toObject();
        for (auto it = row.constBegin(); it != row.constEnd(); ++it) {
            const QJsonArray action = it->toArray();
            const Cell cell = it->isArray() ? Cell{Cell::Kind(action.at(0).toInt()), action.at(1).toInt()}
                                            : Cell{Cell::Goto, it->toInt(-1)};
            const int limit = cell.kind == Cell::Reduce ? int(data->productions.size()) : data->states;
            if (cell.kind < Cell::Shift || (it->isArray() && cell.kind > Cell::Accept) || cell.target < 0
                || cell.target >= limit)
                return std::nullopt;
            data->cells[size_t(state) * size_t(data->symbols) + size_t(it.key().toInt())] = cell;
        }
    }
    NativeParser result;
    result.d = std::move(data);
    return result;
}

QByteArray NativeParser::plan(const QString &text) const
{
    const std::optional<std::vector<Token>> tokens = d->scanner.scan(text);
    if (!tokens)
        return {};
    std::vector<std::array<qint32, 4>> steps;
    steps.reserve(tokens->size() * 2);
    std::vector<qint32> states{0};
    size_t next = 0;
    qint32 lastShift = -1;
    int withoutToken = 0;
    while (true) {
        if (qsizetype(steps.size()) > MaximumSteps || ++withoutToken > StepsWithoutToken)
            return {};
        const Token &token = (*tokens)[next];
        const Cell cell = d->cell(states.back(), token.symbol);
        if (cell.kind == Cell::Shift) {
            lastShift = qint32(steps.size());
            steps.push_back({Shift, token.start, token.end, token.line});
            states.push_back(cell.target);
            next = std::min(next + 1, tokens->size() - 1);
            withoutToken = 0;
        } else if (cell.kind == Cell::Reduce) {
            const Production &production = d->productions[size_t(cell.target)];
            if (production.length < 0 || size_t(production.length) >= states.size())
                return {};
            if (production.copied == 0)
                steps.push_back({cell.target, production.length, lastShift, 0});
            else if (production.length > 1)
                steps.push_back({Copy, production.length, production.copied, 0});
            states.resize(states.size() - size_t(production.length));
            const Cell following = d->cell(states.back(), production.symbol);
            if (following.kind != Cell::Goto)
                return {};
            states.push_back(following.target);
        } else if (cell.kind == Cell::Accept) {
            steps.push_back({Accept, 0, 0, 0});
            break;
        } else {
            steps.push_back({Problem, qint32(next), lastShift, qint32(states.size())});
            break;
        }
    }
    QByteArray result(reinterpret_cast<const char *>(steps.data()), qsizetype(steps.size() * sizeof(steps[0])));
    if (steps.back()[0] == Problem)
        result.append(reinterpret_cast<const char *>(states.data()), qsizetype(states.size() * sizeof(states[0])));
    return result;
}

} // namespace flaci::generator
