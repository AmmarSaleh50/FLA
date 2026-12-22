// The table is built like by Jison, so the trees are those of the original.
#include "lalrtree.h"
#include "core/grid.h"
#include "core/i18n.h"
#include "core/lr.h"

#include <QBitArray>
#include <algorithm>
#include <map>
#include <ranges>
#include <vector>

namespace flaci::grammars {

namespace {

constexpr int EndSymbol = 0;
constexpr int StartSymbol = 1;
constexpr int StepsWithoutToken = 100'000; ///< grammars like "A -> A" can reduce forever
const QString EofToken = QStringLiteral("EOF");

struct Production {
    int symbol = 0;
    std::vector<int> handle;
    const Rule *rule = nullptr;
    const Alternative *alternative = nullptr;
};

struct Item {
    int production = 0;
    int dot = 0;
    auto operator<=>(const Item &) const = default;
};
using Items = std::vector<Item>;

class LalrParser {
public:
    explicit LalrParser(const Grammar &grammar) : m_grammar(grammar)
    {
        buildProductions();
        buildStates();
        buildFirst();
        buildFollow();
        buildTable();
    }

    TreeNode parse(const QStringList &tokens) const { return buildTree(reductions(tokens)); }

private:
    int idOf(const Symbol &symbol)
    {
        const auto [it, isNew] = m_ids.try_emplace({symbol.name, symbol.nonterminal}, m_symbolCount);
        m_symbolCount += isNew;
        return it->second;
    }

    void buildProductions()
    {
        if (m_grammar.rules.isEmpty())
            throw Error(T("ERRORS.LALR1GENERATORCONFLICTS"));
        m_productions.push_back({StartSymbol, {idOf({m_grammar.rules.constFirst().name, true}), EndSymbol}});
        for (const Rule &rule : m_grammar.rules) {
            for (const Alternative &alternative : rule.alternatives) {
                Production production{idOf({rule.name, true}), {}, &rule, &alternative};
                for (const Symbol &symbol : alternative.symbols)
                    production.handle.push_back(idOf(symbol));
                m_productions.push_back(std::move(production));
            }
        }
        m_productionsOf.resize(size_t(m_symbolCount));
        for (const auto [number, production] : std::views::enumerate(m_productions))
            m_productionsOf[size_t(production.symbol)].push_back(int(number));
    }

    const std::vector<int> &productionsOf(int symbol) const { return m_productionsOf[size_t(symbol)]; }
    const Production &productionOf(const Item &item) const { return m_productions[size_t(item.production)]; }
    bool isComplete(const Item &item) const { return size_t(item.dot) == productionOf(item).handle.size(); }
    int markedSymbol(const Item &item) const { return productionOf(item).handle[size_t(item.dot)]; }

    Items closure(Items items) const
    {
        std::vector<bool> expanded(size_t(m_symbolCount), false);
        for (size_t i = 0; i < items.size(); ++i) { // the list grows
            if (isComplete(items[i]))
                continue;
            const int symbol = markedSymbol(items[i]);
            if (expanded[size_t(symbol)])
                continue;
            expanded[size_t(symbol)] = true;
            for (const int production : productionsOf(symbol))
                if (const Item item{production, 0}; !std::ranges::contains(items, item))
                    items.push_back(item);
        }
        return items;
    }

    void buildStates()
    {
        std::map<Items, int> known; // equal kernels have equal closures
        m_states.push_back(closure({{0, 0}}));
        m_edges.emplace_back();
        for (size_t current = 0; current < m_states.size(); ++current) {
            std::map<int, Items> kernels;
            for (const Item &item : m_states[current])
                if (!isComplete(item) && markedSymbol(item) != EndSymbol)
                    kernels[markedSymbol(item)].push_back({item.production, item.dot + 1});
            for (const auto &[symbol, kernel] : kernels) {
                Items key = kernel;
                std::ranges::sort(key);
                const auto [it, isNew] = known.try_emplace(std::move(key), int(m_states.size()));
                if (isNew) {
                    m_states.push_back(closure(kernel));
                    m_edges.emplace_back();
                }
                m_edges[current].insert({symbol, it->second});
            }
        }
    }

    /// Adds what the symbols from `position` on can start with; true if all of them can be empty.
    bool addFirst(QBitArray &set, const std::vector<int> &handle, size_t position) const
    {
        for (const int symbol : handle | std::views::drop(position)) {
            set |= m_first[size_t(symbol)];
            if (!m_nullable[size_t(symbol)])
                return false;
        }
        return true;
    }

    void buildFirst()
    {
        m_nullable.assign(size_t(m_symbolCount), false);
        m_first.assign(size_t(m_symbolCount), QBitArray(m_symbolCount));
        for (int symbol = 0; symbol < m_symbolCount; ++symbol)
            if (productionsOf(symbol).empty())
                m_first[size_t(symbol)].setBit(symbol);
        for (bool changed = true; changed;) {
            changed = false;
            for (const Production &production : m_productions) {
                const auto symbol = size_t(production.symbol);
                QBitArray first = m_first[symbol];
                const bool nullable = addFirst(first, production.handle, 0) || m_nullable[symbol];
                changed = changed || nullable != m_nullable[symbol] || first != m_first[symbol];
                m_nullable[symbol] = nullable;
                m_first[symbol] = std::move(first);
            }
        }
    }

    /// Symbols that can follow a nonterminal read in a certain state.
    void buildFollow()
    {
        struct Inclusion {
            QBitArray *target;
            const QBitArray *source;
        };
        std::vector<Inclusion> inclusions;
        const auto followOf = [this](int state, int symbol) {
            return &m_follow.try_emplace({state, symbol}, m_symbolCount).first->second;
        };
        for (const auto [start, items] : std::views::enumerate(m_states)) {
            for (const Item &item : items) {
                if (item.dot != 0)
                    continue;
                const Production &production = productionOf(item);
                const QBitArray *whole = followOf(int(start), production.symbol);
                int state = int(start);
                for (const auto [i, symbol] : std::views::enumerate(production.handle)) {
                    if (symbol == EndSymbol)
                        break;
                    if (!productionsOf(symbol).empty()) {
                        QBitArray *follow = followOf(state, symbol);
                        if (addFirst(*follow, production.handle, size_t(i) + 1))
                            inclusions.push_back({follow, whole});
                    }
                    state = m_edges[size_t(state)].at(symbol);
                }
            }
        }
        for (bool changed = true; changed;) {
            changed = false;
            for (const auto &[target, source] : inclusions) {
                const QBitArray united = *target | *source;
                changed = changed || united != *target;
                *target = united;
            }
        }
    }

    void buildTable()
    {
        const int states = int(m_states.size());
        // As in Jison, productions with the same right hand side share their lookaheads.
        std::vector<std::map<std::vector<int>, QBitArray>> lookaheads(m_states.size());
        for (const auto &[transition, follow] : m_follow) {
            for (const int number : productionsOf(transition.second)) {
                const std::vector<int> &handle = m_productions[size_t(number)].handle;
                if (number == 0)
                    continue;
                int state = transition.first;
                for (const int symbol : handle)
                    state = m_edges[size_t(state)].at(symbol);
                lookaheads[size_t(state)].try_emplace(handle, m_symbolCount).first->second |= follow;
            }
        }
        m_actions = Grid<lr::Action>(states, m_symbolCount);
        for (int state = 0; state < states; ++state) {
            for (const auto &[symbol, target] : m_edges[size_t(state)])
                m_actions[state, symbol] = {productionsOf(symbol).empty() ? lr::Action::Shift : lr::Action::Goto, target};
            for (const Item &item : m_states[size_t(state)])
                if (!isComplete(item) && markedSymbol(item) == EndSymbol)
                    m_actions[state, EndSymbol] = {lr::Action::Accept, 0};
            // Conflicts: shift before reduce, and the first reduction.
            for (const Item &item : m_states[size_t(state)]) {
                if (!isComplete(item))
                    continue;
                const QBitArray &symbols = lookaheads[size_t(state)].at(productionOf(item).handle);
                for (int symbol = 0; symbol < m_symbolCount; ++symbol)
                    if (symbols.testBit(symbol) && m_actions[state, symbol].type == lr::Action::None)
                        m_actions[state, symbol] = {lr::Action::Reduce, item.production};
            }
        }
    }

    /// Numbers of the productions in the order in which they are applied.
    std::vector<int> reductions(const QStringList &tokens) const
    {
        std::vector<int> input;
        for (const QString &token : tokens)
            input.push_back(m_ids.at({token, false}));
        if (const auto eof = m_ids.find({EofToken, false}); eof != m_ids.end())
            input.push_back(eof->second);
        input.push_back(EndSymbol);

        std::vector<int> result, states{0};
        int steps = 0;
        for (auto token = input.cbegin(); ++steps <= StepsWithoutToken;) {
            const lr::Action action = m_actions[states.back(), *token];
            if (action.type == lr::Action::Accept)
                return result;
            if (action.type == lr::Action::Shift) {
                states.push_back(action.target);
                ++token;
                steps = 0;
            } else if (action.type == lr::Action::Reduce) {
                const Production &production = m_productions[size_t(action.target)];
                states.resize(states.size() - production.handle.size());
                states.push_back(m_actions[states.back(), production.symbol].target);
                result.push_back(action.target);
            } else {
                break;
            }
        }
        throw Error(T("ERRORS.LALR1GENERATORCONFLICTS"));
    }

    TreeNode buildTree(const std::vector<int> &reductions) const
    {
        std::vector<TreeNode> nodes; // of the nonterminals
        for (const int number : reductions) {
            const Production &production = m_productions[size_t(number)];
            const QList<Symbol> &symbols = production.alternative->symbols;
            TreeNode node = makeNode(production.rule->name, m_grammar);
            auto value = nodes.end() - std::ranges::count_if(symbols, &Symbol::nonterminal);
            const auto used = value;
            for (const Symbol &symbol : symbols)
                node.children.push_back(symbol.nonterminal ? std::move(*value++) : makeNode(symbol.name, m_grammar));
            if (symbols.isEmpty())
                node.children.push_back(makeNode(QString(), m_grammar));
            nodes.erase(used, nodes.end());
            nodes.push_back(std::move(node));
        }
        return std::move(nodes.back());
    }

    const Grammar &m_grammar;
    std::map<std::pair<QString, bool>, int> m_ids; ///< by name and "is a nonterminal"
    int m_symbolCount = 2;
    std::vector<Production> m_productions; ///< the first one is start -> first rule, end
    std::vector<std::vector<int>> m_productionsOf; ///< by symbol, empty for terminals
    std::vector<Items> m_states;
    std::vector<std::map<int, int>> m_edges; ///< by state: symbol -> next state
    std::vector<bool> m_nullable;
    std::vector<QBitArray> m_first;
    std::map<std::pair<int, int>, QBitArray> m_follow; ///< by state and nonterminal
    Grid<lr::Action> m_actions;                        ///< [state, symbol]
};

} // namespace

TreeNode lalrTree(const Grammar &grammar, const QString &word)
{
    return LalrParser(grammar).parse(tokenize(grammar, word));
}

} // namespace flaci::grammars
