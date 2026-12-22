// Drives the compiler editor like a user.
#include "core/grammar.h"
#include "core/i18n.h"
#include "core/storage.h"
#include "gui/rulediagram.h"
#include "gui/theme.h"
#include "modules/vcc/codeeditor.h"
#include "modules/vcc/compilereditor.h"
#include "modules/vcc/tokenlist.h"

#include <QCheckBox>
#include <QComboBox>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalSpy>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QTextBlock>
#include <QTextBrowser>
#include <QTextLayout>

using namespace flaci;
using namespace flaci::gui;

namespace {

QJsonObject json(QString text)
{
    return QJsonDocument::fromJson(text.replace(QLatin1Char('\''), QLatin1Char('"')).toUtf8()).object();
}

/// Adds numbers separated by "+".
CompilerDefinition sums()
{
    CompilerDefinition definition;
    definition.id = "local1";
    definition.name = "Sums";
    definition.lastInput = "1 + 20+3";
    definition.grammar = json(
        "{'globalCode':'function number(t) { return parseInt(t); }',"
        "'lex':{'rules':[{'name':'Num','expression':'[0-9]+'},{'name':'plus','expression':'\\\\+'},"
        "{'name':'IGNORE','expression':'[ ]+'}]},"
        "'bnf':[{'name':'e','rhs':[[[{'name':'e','type':'nt'},{'name':'plus','type':'t'},{'name':'Num','type':'t'}],"
        "'$$ = $1 + number($3);'],[[{'name':'Num','type':'t'}],'$$ = number($1);']]}]}");
    return definition;
}

/// S -> a S | ε, suitable for LL(1).
CompilerDefinition words()
{
    CompilerDefinition definition;
    definition.lastInput = "aaa";
    definition.grammar = json("{'lex':{'rules':[{'name':'a','expression':'a'}]},'bnf':[{'name':'S','rhs':["
                              "[[{'name':'a','type':'t'},{'name':'S','type':'nt'}],'$$ = $2 + 1;'],[[],'$$ = 0;']]}]}");
    return definition;
}

struct Editor : CompilerEditor {
    explicit Editor(const CompilerDefinition &definition) : CompilerEditor(definition)
    {
        resize(1400, 900);
        show();
        activateWindow();
    }
    template <typename T = QPushButton> T *find(const char *name, const char *panel = nullptr) const
    {
        const QWidget *parent = panel ? findChild<QWidget *>(QLatin1String(panel)) : this;
        return parent->findChild<T *>(QLatin1String(name));
    }
    void click(const char *name, const char *panel = nullptr) const
    {
        auto *button = find<QAbstractButton>(name, panel);
        QVERIFY2(button, name);
        QVERIFY2(button->isVisible() && button->isEnabled(), name);
        QTest::mouseClick(button, Qt::LeftButton);
    }
    QString test(const char *panel) const
    {
        click("runTest", panel);
        return find<QPlainTextEdit>("testOutput", panel)->toPlainText();
    }
    QLineEdit *field(const char *name, int index) const
    {
        // in the order of the layout; replaced cards are deleted later
        const QLayout *cards = tokens()->widget()->layout();
        return cards->itemAt(index)->widget()->findChild<QLineEdit *>(QLatin1String(name));
    }
    TokenList *tokens() const { return findChild<TokenList *>(); }
    RuleDiagram *diagram() const { return findChild<RuleDiagram *>(); }
    QPlainTextEdit *code() const { return find<QPlainTextEdit>("codeEditor"); }
    QString symbols(int rule, int alternative) const
    {
        QStringList names;
        for (const Symbol &symbol : diagram()->rules()[rule].alternatives[alternative].symbols)
            names.append(symbol.name);
        return names.join(' ');
    }
    QString tokenNames() const
    {
        QStringList names;
        for (const LexRule &token : tokens()->tokens())
            names.append(token.name);
        return names.join(' ');
    }
};

void type(QWidget *field, const QString &text)
{
    field->setFocus();
    QTest::keyClick(field, Qt::Key_A, Qt::ControlModifier);
    QTest::keyClicks(field, text);
}

} // namespace

class VccTest : public QObject {
    Q_OBJECT
    QTemporaryDir m_directory;

private slots:
    void initTestCase()
    {
        Storage::instance().setFile(m_directory.filePath("storage.json"));
        applyTheme();
    }

    void compilesInput()
    {
        Editor editor(sums());
        editor.click("openCompilerTest");
        QCOMPARE(editor.test("compilerTest"), "24");
        type(editor.find<QPlainTextEdit>("testInput", "compilerTest"), "4+");
        QVERIFY(editor.test("compilerTest").startsWith("Error: Parse error on line 1"));
        QCOMPARE(editor.definition().lastInput, "4+");
        // the panels replace each other and share the input
        editor.click("openScannerTest");
        QVERIFY(!editor.find<QWidget>("compilerTest")->isVisible());
        QCOMPARE(editor.find<QPlainTextEdit>("testInput", "scannerTest")->toPlainText(), "4+");
    }

    void scansInput()
    {
        Editor editor(sums());
        editor.click("openScannerTest");
        QVERIFY(!editor.find("openScannerTest")->isVisible());
        QCOMPARE(editor.test("scannerTest"), "([Num,\"1\"], [plus,\"+\"], [Num,\"20\"], [plus,\"+\"], [Num,\"3\"])");
        editor.click("closePanel", "scannerTest");
        QVERIFY(editor.find("openScannerTest")->isVisible());
    }

    void reportsInvalidExpressions()
    {
        Editor editor(sums());
        editor.tokens()->setExpression(0, "[0-9");
        editor.click("openScannerTest");
        const QString output = editor.test("scannerTest");
        QVERIFY2(output.contains("Maybe a regular expression in your tokens is invalid."), qPrintable(output));
        QVERIFY(editor.find("openHints")->isVisible());
        editor.click("openHints");
        QVERIFY(editor.find<QWidget>("hints")->isVisible());
        QVERIFY(!editor.find<QPlainTextEdit>("buildOutput")->toPlainText().isEmpty());
        editor.tokens()->setExpression(0, "[0-9]+");
        editor.click("runTest", "scannerTest");
        QVERIFY(!editor.find("openHints")->isVisible());
        QVERIFY(!editor.find<QWidget>("hints")->isVisible());
    }

    void reportsConflicts()
    {
        CompilerDefinition definition;
        definition.grammar = json("{'lex':{'rules':[{'name':'a','expression':'a'}]},'bnf':[{'name':'S','rhs':["
                                  "[[{'name':'S','type':'nt'},{'name':'S','type':'nt'}],''],[[{'name':'a','type':'t'}],'']]}]}");
        Editor editor(definition);
        const QString output = editor.find<QPlainTextEdit>("buildOutput")->toPlainText();
        QVERIFY(output.startsWith(T("ERRORS.LALR1GENERATORCONFLICTS") + "\n\nConflict in grammar"));
        QVERIFY(editor.find("openTable")->isEnabled());
    }

    void showsParseTable()
    {
        Editor editor(sums());
        editor.click("openTable");
        const auto *table = editor.find<QTableWidget>("parseTable");
        QVERIFY(table->isVisible());
        QVERIFY(table->rowCount() > 4);
        QCOMPARE(table->horizontalHeaderItem(0)->text(), "$end");
        QVERIFY(!editor.find("closeEditor")->isVisible());
    }

    void switchesGenerator()
    {
        Editor editor(words());
        QSignalSpy changed(&editor, &CompilerEditor::changed);
        editor.find<QComboBox>("generator")->setCurrentIndex(1);
        QCOMPARE(editor.definition().generator, "LL1");
        QVERIFY(!editor.find("openTable")->isEnabled());
        editor.click("openCompilerTest");
        QCOMPARE(editor.test("compilerTest"), "111"); // LL(1) parsers use "" for ε, whatever its attribute says
        editor.saveNow();
        QCOMPARE(changed.count(), 1);

        CompilerDefinition leftRecursive = sums();
        leftRecursive.generator = "LL1";
        Editor other(leftRecursive);
        QVERIFY(other.find("openHints")->isVisible());
        QVERIFY(other.find<QPlainTextEdit>("buildOutput")->toPlainText().contains("not LL1"));
    }

    void showsHtml()
    {
        Editor editor(words());
        editor.diagram()->setAction({0, 0}, "$$ = '<b>' + $1 + '</b>';");
        editor.click("openCompilerTest");
        QCOMPARE(editor.test("compilerTest"), "<b>a</b>");
        editor.find<QWidget>("compilerTest")->findChild<QCheckBox *>()->setChecked(true);
        const auto *browser = editor.find<QWidget>("compilerTest")->findChild<QTextBrowser *>();
        QVERIFY(browser->isVisible());
        QCOMPARE(browser->toPlainText(), "a");
    }

    void editsTokens()
    {
        Editor editor(sums());
        editor.click("addToken");
        QCOMPARE(editor.tokenNames(), "token1 Num plus IGNORE");
        QCOMPARE(editor.tokens()->selected(), 0);
        QTRY_VERIFY(editor.field("tokenName", 0)->hasFocus());
        type(editor.field("tokenName", 0), "minus");
        type(editor.field("tokenExpression", 0), "-");
        QTRY_COMPARE(editor.tokens()->tokens()[0].expression, "-"); // applied after a pause
        QCOMPARE(editor.tokenNames(), "minus Num plus IGNORE");
        editor.tokens()->addToken();
        editor.tokens()->addToken();
        QCOMPARE(editor.tokenNames(), "token2 token1 minus Num plus IGNORE");
        // names contain no blanks, and an empty one is not accepted
        type(editor.field("tokenName", 0), "x y");
        QTest::keyClick(editor.field("tokenName", 0), Qt::Key_Return);
        QCOMPARE(editor.tokens()->tokens()[0].name, "xy");
        editor.field("tokenName", 0)->clear();
        QTest::keyClick(editor.field("tokenName", 0), Qt::Key_Return);
        QCOMPARE(editor.field("tokenName", 0)->text(), "xy");
    }

    void renamesAndRemovesTokensInRules()
    {
        Editor editor(sums());
        type(editor.field("tokenName", 0), "Number");
        QTest::keyClick(editor.field("tokenName", 0), Qt::Key_Return);
        QCOMPARE(editor.symbols(0, 0), "e plus Number");
        QCOMPARE(editor.symbols(0, 1), "Number");
        editor.click("undo"); // token and rules are one step
        QCOMPARE(editor.symbols(0, 0), "e plus Num");
        QCOMPARE(editor.tokenNames(), "Num plus IGNORE");
        QVERIFY(!editor.find("undo")->isEnabled());

        editor.tokens()->removeToken(1);
        QCOMPARE(editor.symbols(0, 0), "e Num");
        editor.click("undo");
        QCOMPARE(editor.symbols(0, 0), "e plus Num");
    }

    void dragsTokens()
    {
        Editor editor(sums());
        QTest::qWait(50);
        QWidget *area = editor.tokens()->widget();
        const auto center = [&](int index) {
            const QWidget *card = editor.field("tokenExpression", index)->parentWidget();
            return card->mapTo(area, QPoint(5, card->height() / 2));
        };
        const QPoint from = center(0), to = center(1) + QPoint(0, 10);
        QTest::mousePress(area, Qt::LeftButton, {}, from);
        QTest::mouseMove(area, from + QPoint(0, 30));
        QTest::mouseMove(area, to);
        QTest::mouseRelease(area, Qt::LeftButton, {}, to);
        QCOMPARE(editor.tokenNames(), "plus Num IGNORE");
        QCOMPARE(editor.tokens()->selected(), 1);
        editor.click("undo");
        QCOMPARE(editor.tokenNames(), "Num plus IGNORE");
    }

    void editsCode()
    {
        Editor editor(sums());
        QCOMPARE(editor.code()->toPlainText(), "function number(t) { return parseInt(t); }");
        editor.diagram()->setSelection({0, 0});
        QCOMPARE(editor.code()->toPlainText(), "$$ = $1 + number($3);");
        QCOMPARE(editor.code()->placeholderText(), "$$ = $1 + $2 + $3;");
        type(editor.code(), "$$ = $1 * number($3);");
        QVERIFY(!editor.find("undo")->isEnabled()); // the step follows after a pause …
        editor.diagram()->setSelection({});
        QVERIFY(editor.find("undo")->isEnabled()); // … or with the next action
        QCOMPARE(editor.diagram()->rules()[0].alternatives[0].action, "$$ = $1 * number($3);");
        type(editor.code(), "function number(t) { return 2 * t; }");
        editor.click("openCompilerTest");
        QCOMPARE(editor.test("compilerTest"), "480"); // 2 * 40 * 6
        QCOMPARE(editor.definition().grammar.value("globalCode").toString(), "function number(t) { return 2 * t; }");

        editor.click("undo");
        QCOMPARE(editor.code()->toPlainText(), "function number(t) { return parseInt(t); }");
        QCOMPARE(editor.test("compilerTest"), "60");
        editor.click("undo");
        QCOMPARE(editor.test("compilerTest"), "24");
        editor.click("redo");
        editor.click("redo");
        QCOMPARE(editor.test("compilerTest"), "480");
        QVERIFY(!editor.find("redo")->isEnabled());
    }

    void undoIncludesUnfinishedEditing()
    {
        Editor editor(sums());
        type(editor.code(), "var x;");
        editor.saveNow(); // makes the step
        type(editor.code(), "var y;");
        QTest::mouseClick(editor.find("undo"), Qt::LeftButton);
        QCOMPARE(editor.code()->toPlainText(), "var x;");
        editor.click("redo");
        QCOMPARE(editor.code()->toPlainText(), "var y;");
    }

    void createsCompilerFromScratch()
    {
        Editor editor({});
        editor.click("addRule");
        QCOMPARE(editor.diagram()->rules().size(), 1);
        editor.diagram()->setSelection({0, 0});
        // the panel for new elements creates a token
        editor.diagram()->showAddPanel({10, 10});
        QPushButton *create = nullptr;
        for (QPushButton *button : editor.diagram()->findChildren<QPushButton *>())
            if (button->text() == "+ " + T("TDIAG.ADDTOKEN"))
                create = button;
        QVERIFY(create);
        QTest::mouseClick(create, Qt::LeftButton);
        QCOMPARE(editor.symbols(0, 0), "token1");
        QTRY_VERIFY(editor.field("tokenName", 0)->hasFocus());
        type(editor.field("tokenName", 0), "word");
        type(editor.field("tokenExpression", 0), "[a-z]+");
        editor.diagram()->setSelection({0, 0});
        type(editor.code(), "$$ = $1.toUpperCase();");
        editor.click("openCompilerTest");
        type(editor.find<QPlainTextEdit>("testInput", "compilerTest"), "hello");
        QCOMPARE(editor.test("compilerTest"), "HELLO");
        QCOMPARE(editor.symbols(0, 0), "word");
    }

    void limitsHistory()
    {
        Editor editor(sums());
        for (int i = 0; i < 70; ++i)
            editor.tokens()->setExpression(0, QString(i + 1, 'x'));
        int steps = 0;
        for (; editor.find("undo")->isEnabled(); ++steps)
            editor.click("undo");
        QCOMPARE(steps, 49);
        QCOMPARE(editor.tokens()->tokens()[0].expression.size(), 21);
        editor.tokens()->setExpression(0, "new");
        QVERIFY(!editor.find("redo")->isEnabled());
    }

    void savesAfterAPause()
    {
        Editor editor(sums());
        QSignalSpy changed(&editor, &CompilerEditor::changed);
        editor.saveNow();
        QCOMPARE(changed.count(), 0);
        editor.tokens()->setExpression(0, "[0-7]+");
        editor.tokens()->setExpression(0, "[0-8]+");
        QCOMPARE(changed.count(), 0);
        QTRY_COMPARE_WITH_TIMEOUT(changed.count(), 1, 4000);
        const QJsonArray rules = editor.definition().grammar.value("lex").toObject().value("rules").toArray();
        QCOMPARE(rules[0].toObject().value("expression").toString(), "[0-8]+");

        QSignalSpy closed(&editor, &CompilerEditor::closeRequested);
        type(editor.field("tokenExpression", 0), "[0-1]+");
        editor.click("closeEditor");
        QCOMPARE(changed.count(), 2);
        QCOMPARE(closed.count(), 1);
    }

    void keepsDefinition()
    {
        const CompilerDefinition definition = sums();
        Editor editor(definition);
        QCOMPARE(editor.definition().grammar, definition.grammar);
        QCOMPARE(editor.definition().id, definition.id);
    }

    void presetsAreReadOnly()
    {
        CompilerDefinition definition = sums();
        definition.preset = true;
        Editor editor(definition);
        QSignalSpy changed(&editor, &CompilerEditor::changed);
        for (const char *name : {"addToken", "addRule", "undo", "redo"})
            QVERIFY(!editor.find(name)->isVisible());
        QVERIFY(!editor.find<QComboBox>("generator")->isEnabled());
        QVERIFY(editor.field("tokenName", 0)->isReadOnly());
        QWidget *canvas = editor.diagram()->widget();
        const QPoint element = editor.diagram()->rectOf({0, 0, 1}).center().toPoint();
        QTest::mouseClick(canvas, Qt::LeftButton, {}, element);
        QCOMPARE(editor.diagram()->selection(), (RuleSelection{0, 0, 1}));
        QCOMPARE(editor.code()->toPlainText(), "$$ = $1 + number($3);");
        QTest::keyClick(canvas, Qt::Key_Delete);
        QTest::mouseDClick(canvas, Qt::LeftButton, {}, element);
        QTest::keyClicks(editor.code(), "x");
        editor.click("openCompilerTest");
        type(editor.find<QPlainTextEdit>("testInput", "compilerTest"), "4+5");
        QCOMPARE(editor.test("compilerTest"), "9");
        editor.saveNow();
        QCOMPARE(changed.count(), 0);
        QCOMPARE(editor.definition().grammar, definition.grammar);
    }

    void remembersPanelSize()
    {
        Storage::instance().setValue("sAttributePanelSize", "0");
        {
            Editor editor(sums());
            QVERIFY(!editor.find("smallerCode")->isVisible());
            const int height = editor.code()->height();
            editor.click("largerCode");
            editor.click("largerCode");
            QVERIFY(!editor.find("largerCode")->isVisible());
            QTRY_VERIFY(editor.code()->height() > 2 * height);
        }
        QCOMPARE(Storage::instance().value("sAttributePanelSize"), "2");
        Editor editor(sums());
        QVERIFY(!editor.find("largerCode")->isVisible());
        editor.click("smallerCode");
        QCOMPARE(Storage::instance().value("sAttributePanelSize"), "1");
    }

    void highlightsJavaScript_data()
    {
        QTest::addColumn<QString>("code");
        QTest::addColumn<QString>("kinds"); // per character of the last line; "." is not coloured
        QTest::newRow("keywords") << "var x=1;" << "kkk.d.n.";
        QTest::newRow("division") << "a/b/c" << ".....";
        QTest::newRow("expression") << "x=/a[/]b/g;" << "..eeeeeeee.";
        QTest::newRow("string") << "'a\\'b'+1" << "ssssss.n";
        QTest::newRow("comment") << "1//x" << "nccc";
        QTest::newRow("open comment") << "/* a\nb */1" << "ccccn";
        QTest::newRow("template") << "`a\nb`+1" << "ss.n";
        QTest::newRow("member") << "a.new" << ".....";
        QTest::newRow("$") << "$$=null" << "...aaaa";
    }

    void highlightsJavaScript()
    {
        QFETCH(QString, code);
        QFETCH(QString, kinds);
        const QMap<QString, QChar> letters{{"#770088", 'k'}, {"#221199", 'a'}, {"#116644", 'n'}, {"#aa1111", 's'},
                                           {"#aa5500", 'c'}, {"#ff5500", 'e'}, {"#0000ff", 'd'}};
        CodeEditor editor(CodeEditor::Language::JavaScript);
        editor.showText(code);
        editor.findChild<QSyntaxHighlighter *>()->rehighlight();
        const QTextBlock line = editor.document()->lastBlock();
        QString result(line.text().size(), '.');
        for (const QTextLayout::FormatRange &range : line.layout()->formats())
            for (int i = range.start; i < range.start + range.length; ++i)
                result[i] = letters.value(range.format.foreground().color().name(), '?');
        QCOMPARE(result, kinds);
    }
};

QTEST_MAIN(VccTest)
#include "vcctest.moc"
