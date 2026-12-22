#include "earley.h"

#include <functional>
#include <unordered_map>
#include <unordered_set>

namespace flaci::grammars {

namespace {

const QString StartRule = QStringLiteral("__START__");
const QString Epsilon = QStringLiteral("EPSILON");
constexpr int MaxDepth = 3000;        // the original hits the limit of the JavaScript stack
constexpr int MaxCombinations = 2000000;

int skipEpsilon(const QStringList &symbols, int dot)
{
    while (dot < symbols.size() && symbols[dot] == Epsilon)
        ++dot;
    return dot;
}

} // namespace

struct EarleyParser::State {
    QString lhs;
    Production rhs;
    int dot = 0;
    int left = 0;
    int right = 0;
    int id = -1;
    /// For every symbol of the right hand side the states deriving it, ordered by their id.
    std::vector<std::map<int, const State *>> children;

    State(const QString &lhs, const Production &rhs, int dot, int left, int right)
        : lhs(lhs), rhs(rhs), dot(dot), left(left), right(right), children(size_t(rhs.symbols.size())) {}

    bool isComplete() const { return dot >= rhs.symbols.size(); }
    bool equals(const State &other) const
    {
        return dot == other.dot && left == other.left && right == other.right && rhs.id == other.rhs.id
            && lhs == other.lhs;
    }
    bool merge(const State &other)
    {
        bool changed = false;
        for (size_t i = 0; i < children.size(); ++i)
            for (const auto &[childId, child] : other.children[i])
                changed |= children[i].insert_or_assign(childId, child).second;
        return changed;
    }
};

EarleyParser::EarleyParser(const QList<Rule> &rules, const QStringList &tokens) : m_tokens(tokens)
{
    if (rules.isEmpty())
        return;
    m_productions.insert(StartRule, {production({rules[0].name})});
    for (const Rule &rule : rules) {
        QList<Production> productions;
        for (const Alternative &alternative : rule.alternatives) {
            QStringList symbols;
            for (const Symbol &symbol : alternative.symbols)
                symbols.append(symbol.name);
            if (symbols.isEmpty())
                symbols.append(Epsilon);
            productions.append(production(symbols));
        }
        m_productions.insert(rule.name, productions);
    }
}

EarleyParser::~EarleyParser() = default;

EarleyParser::Production EarleyParser::production(const QStringList &symbols)
{
    const auto known = m_ids.constFind(symbols);
    const int id = known != m_ids.cend() ? *known : int(m_ids.size());
    m_ids.insert(symbols, id);
    return {symbols, id};
}

bool EarleyParser::add(std::unique_ptr<State> state, int column)
{
    auto &states = m_chart[size_t(column)];
    for (const auto &existing : states)
        if (existing->equals(*state))
            return existing->merge(*state);
    state->id = m_nextId++;
    states.push_back(std::move(state));
    return true;
}

bool EarleyParser::predict(const State &state)
{
    const QString name = state.rhs.symbols[state.dot];
    const int column = state.right;
    bool changed = false;
    const QList<Production> productions = m_productions.value(name);
    for (const Production &rhs : productions)
        changed |= add(std::make_unique<State>(name, rhs, skipEpsilon(rhs.symbols, 0), column, column), column);
    return changed;
}

bool EarleyParser::scan(const State &state)
{
    const QString term = state.rhs.symbols[state.dot];
    const int column = state.right;
    if (column >= m_tokens.size() || m_tokens[column] != term)
        return false;
    return add(std::make_unique<State>(term, production({term}), 1, column, column + 1), column + 1);
}

bool EarleyParser::complete(State &state)
{
    bool changed = false;
    // states added to the same column meanwhile are handled in the next round
    const size_t count = m_chart[size_t(state.left)].size();
    for (size_t i = 0; i < count; ++i) {
        const State &waiting = *m_chart[size_t(state.left)][i];
        if (waiting.isComplete() || waiting.rhs.symbols[waiting.dot] != state.lhs)
            continue;
        auto advanced = std::make_unique<State>(waiting.lhs, waiting.rhs,
                                                skipEpsilon(waiting.rhs.symbols, waiting.dot + 1), waiting.left,
                                                state.right);
        advanced->merge(waiting);
        advanced->children[size_t(waiting.dot)].insert_or_assign(state.id, &state);
        changed |= add(std::move(advanced), state.right);
    }
    return changed;
}

bool EarleyParser::parse()
{
    m_chart.clear();
    m_chart.resize(size_t(m_tokens.size()) + 1);
    m_final = nullptr;
    m_nextId = 0;
    if (m_productions.isEmpty())
        return false;
    add(std::make_unique<State>(StartRule, m_productions.value(StartRule).first(), 0, 0, 0), 0);
    for (auto &column : m_chart) {
        bool changed = true; // repeated because of empty productions
        while (changed) {
            changed = false;
            for (size_t j = 0; j < column.size(); ++j) {
                State &state = *column[j];
                if (state.isComplete())
                    changed |= complete(state);
                else if (m_productions.contains(state.rhs.symbols[state.dot]))
                    changed |= predict(state);
                else
                    changed |= scan(state);
            }
        }
    }
    for (const auto &state : m_chart.back()) {
        if (state->isComplete() && state->lhs == StartRule) {
            m_final = state.get();
            return true;
        }
    }
    return false;
}

QList<ParseTree> EarleyParser::trees() const
{
    std::unordered_map<const State *, QList<ParseTree>> finished;
    std::unordered_set<const State *> active;

    const std::function<const QList<ParseTree> &(const State &)> traverse =
        [&](const State &state) -> const QList<ParseTree> & {
        if (const auto known = finished.find(&state); known != finished.end())
            return known->second;
        // a state deriving itself has infinitely many trees
        if (!active.insert(&state).second || active.size() > MaxDepth)
            throw TooManyTrees();

        QList<ParseTree> result;
        const auto addTree = [&](const QList<ParseTree> &children) {
            if (result.size() >= MaxTrees)
                throw TooManyTrees();
            result.append(std::make_shared<const ParseNode>(ParseNode{state.lhs, state.left, state.right, children}));
        };
        if (state.children.size() == 1 && state.children[0].empty()) {
            const QString &symbol = state.rhs.symbols[0];
            if (state.lhs == symbol)
                addTree({});
            else
                addTree({std::make_shared<const ParseNode>(ParseNode{symbol, state.left, state.right, {}})});
        } else {
            std::vector<QList<ParseTree>> options;
            for (const auto &children : state.children) {
                QList<ParseTree> trees;
                for (const auto &[id, child] : children)
                    trees += traverse(*child);
                options.push_back(trees);
            }
            // all combinations of adjacent subtrees; positions without subtrees are skipped
            QList<ParseTree> stack;
            int combinations = 0;
            const std::function<void(size_t)> combine = [&](size_t position) {
                if (++combinations > MaxCombinations)
                    throw TooManyTrees();
                if (position == options.size()) {
                    addTree(stack);
                    return;
                }
                if (options[position].isEmpty()) {
                    combine(position + 1);
                    return;
                }
                for (const ParseTree &option : options[position]) {
                    if (stack.isEmpty() || stack.last()->right == option->left) {
                        stack.append(option);
                        combine(position + 1);
                        stack.removeLast();
                    }
                }
            };
            combine(0);
        }
        active.erase(&state);
        return finished.emplace(&state, result).first->second;
    };

    QList<ParseTree> result;
    if (m_final)
        for (const ParseTree &tree : traverse(*m_final))
            result += tree->children;
    return result;
}

} // namespace flaci::grammars
