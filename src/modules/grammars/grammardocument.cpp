#include "grammardocument.h"
#include "lalrtree.h"

#include <QJsonArray>
#include <QJsonDocument>

namespace flaci::grammars {

namespace {

const QString TextKey = QStringLiteral("inputText");
const QString WordKey = QStringLiteral("testInput");
const QString LastWordsKey = QStringLiteral("lastInput");

} // namespace

void GrammarDocument::load(const QString &json, const QString &fallbackText)
{
    m_other = QJsonDocument::fromJson(json.toUtf8()).object();
    QString text = m_other.value(TextKey).toString();
    if (text.isEmpty())
        text = fallbackText.isEmpty() ? QStringLiteral("Start -> EPSILON") : fallbackText;
    m_word = m_other.value(WordKey).toString();
    m_lastWords.clear();
    const QJsonArray words = m_other.value(LastWordsKey).toArray();
    for (const QJsonValue &word : words)
        m_lastWords.append(word.toString());
    setText(text);
    m_history = {m_text};
    m_historyPosition = 0;
}

QString GrammarDocument::toJson() const
{
    const Grammar grammar = isValid() ? m_grammar : Grammar();
    QJsonObject object = m_other;
    object.insert(QStringLiteral("bnf"), grammar.rulesToJson());
    object.insert(QStringLiteral("lex"), QJsonObject{{QStringLiteral("rules"), grammar.lexToJson()}});
    object.insert(TextKey, m_text);
    object.insert(WordKey, m_word);
    object.insert(LastWordsKey, QJsonArray::fromStringList(m_lastWords));
    return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
}

void GrammarDocument::setText(const QString &text)
{
    m_text = text;
    m_text.replace(QStringLiteral("ε"), QStringLiteral("EPSILON"));
    try {
        const Grammar grammar = parseBNF(m_text);
        if (!isValid() || grammar.rulesToJson() != m_grammar.rulesToJson())
            clearTrees();
        m_grammar = grammar;
        m_parseError = QString();
    } catch (const Error &error) {
        m_parseError = error.text.isNull() ? QStringLiteral("Error") : error.text;
        clearTrees();
    }
}

void GrammarDocument::renameNonterminal(const QString &oldName, const QString &newName)
{
    Grammar grammar = m_grammar;
    for (Rule &rule : grammar.rules) {
        if (rule.name == oldName)
            rule.name = newName;
        for (Alternative &alternative : rule.alternatives)
            for (Symbol &symbol : alternative.symbols)
                if (symbol.nonterminal && symbol.name == oldName)
                    symbol.name = newName;
    }
    setText(bnfToText(grammar));
}

void GrammarDocument::addUndoStep()
{
    if (!m_history.isEmpty() && m_history.value(m_historyPosition) == m_text)
        return;
    m_history = m_history.first(std::min<qsizetype>(m_historyPosition + 1, m_history.size()));
    m_history.append(m_text);
    if (m_history.size() > MaxHistory)
        m_history.removeFirst();
    m_historyPosition = int(m_history.size()) - 1;
}

void GrammarDocument::undo()
{
    if (canUndo())
        setText(m_history.at(--m_historyPosition));
}

void GrammarDocument::redo()
{
    if (canRedo())
        setText(m_history.at(++m_historyPosition));
}

void GrammarDocument::setWord(const QString &word)
{
    if (word == m_word)
        return;
    m_word = word;
    clearTrees();
}

void GrammarDocument::clearTrees()
{
    m_trees.clear();
    m_tree.reset();
    m_steps.clear();
    m_treeIndex = 0;
    m_tooManyTrees = false;
    m_step = -1;
}

bool GrammarDocument::parseWord()
{
    clearTrees();
    m_lastWords.removeAll(m_word);
    m_lastWords.prepend(m_word);
    if (m_lastWords.size() > MaxLastInputs)
        m_lastWords.resize(MaxLastInputs);

    EarleyParser parser(m_grammar.rules, tokenize(m_grammar, m_word));
    if (!parser.parse())
        throw Error(QString());
    try {
        m_trees = parser.trees();
    } catch (const TooManyTrees &) {
        m_tree = lalrTree(m_grammar, m_word);
        m_tooManyTrees = true;
        layoutTree(*m_tree);
        refreshDerivation();
        return false;
    }
    selectTree(0);
    return true;
}

void GrammarDocument::selectTree(int index)
{
    if (index < 0 || index >= m_trees.size())
        return;
    m_treeIndex = index;
    m_tree = displayTree(m_trees[index], m_grammar);
    layoutTree(*m_tree);
    refreshDerivation();
}

void GrammarDocument::refreshDerivation()
{
    m_steps = derive(*m_tree, m_grammar, m_rightmost, m_step);
    if (m_step >= m_steps.size())
        m_step = -1;
}

void GrammarDocument::nextStep()
{
    if (!hasTrees())
        return;
    ++m_step;
    refreshDerivation();
}

void GrammarDocument::setRightmost(bool rightmost)
{
    m_rightmost = rightmost;
    if (hasTrees())
        refreshDerivation();
}

} // namespace flaci::grammars
