// Compares parser, tree layout and derivation steps with the original (see generate_fixtures.js).
#include "modules/grammars/derivation.h"
#include "modules/grammars/grammardocument.h"
#include "modules/grammars/grammartext.h"
#include "modules/grammars/lalrtree.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTest>

using namespace flaci;
using namespace flaci::grammars;
using flaci::gui::HighlightSpan;
using flaci::gui::highlightLine;

namespace {

QJsonValue toJson(const TreeNode &node)
{
    if (node.children.empty())
        return node.symbol;
    QJsonArray children;
    for (const TreeNode &child : node.children)
        children.append(toJson(child));
    return QJsonArray{node.symbol, children};
}

void collect(const TreeNode &node, QJsonArray &positions, QString &visible)
{
    positions.append(QJsonArray{node.left, node.top});
    visible += QLatin1Char(node.visible ? '1' : '0');
    for (const TreeNode &child : node.children)
        collect(child, positions, visible);
}

QString toText(const QList<Symbol> &symbols)
{
    if (symbols.isEmpty())
        return QStringLiteral("ε");
    QStringList parts;
    for (const Symbol &symbol : symbols)
        parts.append((symbol.nonterminal ? QStringLiteral("nt:") : QStringLiteral("t:")) + symbol.name);
    return parts.join(QLatin1Char(' ')).trimmed();
}

/// The original shows forms consisting of several empty nodes as blank text; the port shows ε.
QString form(const QJsonValue &value)
{
    return value.toString().isEmpty() ? QStringLiteral("ε") : value.toString();
}

} // namespace

class TestDerivation : public QObject {
    Q_OBJECT
private slots:
    void matchesOriginal_data()
    {
        QTest::addColumn<QJsonObject>("expected");
        QFile file(qEnvironmentVariable("FLACI_FIXTURES"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QJsonArray cases = QJsonDocument::fromJson(file.readAll()).array();
        QVERIFY(cases.size() > 700);
        for (qsizetype i = 0; i < cases.size(); ++i)
            QTest::addRow("%d", int(i)) << cases[i].toObject();
    }

    void matchesOriginal()
    {
        QFETCH(QJsonObject, expected);
        const Grammar grammar = parseBNF(expected.value("text").toString());
        const QString word = expected.value("word").toString();
        QStringList tokens;
        try {
            tokens = tokenize(grammar, word);
        } catch (const Error &error) {
            QCOMPARE(error.text, expected.value("error").toString());
            return;
        }
        QVERIFY(!expected.contains("error"));
        QCOMPARE(QJsonArray::fromStringList(tokens), expected.value("tokens").toArray());
        EarleyParser parser(grammar.rules, tokens);
        QCOMPARE(parser.parse(), expected.value("success").toBool());
        if (!expected.value("success").toBool())
            return;
        if (expected.value("tooMany").toBool()) {
            QVERIFY_THROWS_EXCEPTION(TooManyTrees, parser.trees());
            if (expected.contains("lalr"))
                QCOMPARE(toJson(lalrTree(grammar, word)), expected.value("lalr"));
            else
                QVERIFY_THROWS_EXCEPTION(Error, lalrTree(grammar, word));
            return;
        }

        const QList<ParseTree> trees = parser.trees();
        QCOMPARE(trees.size(), expected.value("count").toInteger());
        const QJsonArray expectedTrees = expected.value("trees").toArray();
        for (qsizetype i = 0; i < expectedTrees.size(); ++i)
            QCOMPARE(toJson(displayTree(trees[i], grammar)), expectedTrees[i]);

        TreeNode tree = displayTree(trees[trees.size() / 2], grammar);
        layoutTree(tree);
        QJsonArray positions;
        QString visible;
        collect(tree, positions, visible);
        QCOMPARE(positions, expected.value("layout").toArray());

        for (const bool right : {false, true}) {
            const QJsonObject derivation = expected.value(right ? "right" : "left").toObject();
            const QList<DerivationStep> all = derive(tree, grammar, right);
            const QJsonArray list = derivation.value("list").toArray();
            QCOMPARE(all.size(), list.size());
            for (qsizetype i = 0; i < list.size(); ++i) {
                QCOMPARE(toText(all[i].form), form(list[i][0]));
                const QString rule = all[i].rule.isEmpty()
                    ? QString() : QStringLiteral("nt:") + all[i].rule + QStringLiteral("→") + toText(all[i].expansion);
                QCOMPARE(rule, list[i][1].toString());
            }
            const QJsonArray steps = derivation.value("steps").toArray();
            for (qsizetype i = 0; i < steps.size(); ++i) {
                const QList<DerivationStep> part = derive(tree, grammar, right, int(i));
                QCOMPARE(part.size(), steps[i][1].toInteger());
                QCOMPARE(toText(part.constLast().form), form(steps[i][2]));
                positions = {};
                visible.clear();
                collect(tree, positions, visible);
                QCOMPARE(visible, steps[i][3].toString());
            }
        }
    }

    void stepsEndWithWholeTree()
    {
        GrammarDocument document;
        document.load(QStringLiteral("{\"inputText\":\"S -> a S | EPSILON\",\"testInput\":\"a\"}"));
        QVERIFY(document.parseWord());
        QList<qsizetype> sizes;
        for (int i = 0; i < 5; ++i) {
            document.nextStep();
            sizes.append(document.steps().size());
        }
        QCOMPARE(sizes, (QList<qsizetype>{1, 2, 3, 3, 1})); // S; aS; a; everything again; restart
    }

    void manyTreesFallBack()
    {
        GrammarDocument document;
        document.load(QStringLiteral("{\"inputText\":\"S -> S S | a\",\"testInput\":\"aaaaaaaaaaaaaaaaaaaaaaaa\"}"));
        QVERIFY(!document.parseWord());
        QVERIFY(document.hasTrees() && document.hasTooManyTrees());
        QCOMPARE(document.treeCount(), 1);
        QCOMPARE(document.steps().size(), 48); // 23 times S S, 24 times a, final form
    }

    void historyIsLimited()
    {
        GrammarDocument document;
        document.load(QStringLiteral("{}"));
        QCOMPARE(document.text(), QStringLiteral("Start -> EPSILON"));
        for (int i = 0; i < 60; ++i) {
            document.setText(QStringLiteral("S -> a%1").arg(i));
            document.addUndoStep();
        }
        int count = 0;
        for (; document.canUndo(); ++count)
            document.undo();
        QCOMPARE(count, GrammarDocument::MaxHistory - 1);
        document.redo();
        document.setText(QStringLiteral("S -> new"));
        document.addUndoStep();
        QVERIFY(!document.canRedo());
        document.undo();
        QCOMPARE(document.text(), QStringLiteral("S -> a11"));
    }

    void highlighting()
    {
        using S = HighlightSpan;
        QCOMPARE(highlightLine(QStringLiteral("S -> ab Sx | EPSILON"), {QStringLiteral("Sx"), QStringLiteral("S")},
                               {QStringLiteral("ab"), QStringLiteral("a")}),
                 (QList<S>{{0, 1, S::Nonterminal}, {2, 2, S::Arrow}, {5, 2, S::Terminal}, {8, 2, S::Nonterminal},
                           {11, 1, S::Stroke}, {13, 7, S::Epsilon}}));
    }
};

QTEST_MAIN(TestDerivation)
#include "test_derivation.moc"
