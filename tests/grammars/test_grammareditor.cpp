// Drives the grammar module like a user.
#include "core/automaton.h"
#include "core/i18n.h"
#include "gui/module.h"
#include "gui/rulediagram.h"
#include "gui/theme.h"
#include "modules/grammars/grammareditor.h"
#include "modules/grammars/grammartext.h"
#include "modules/grammars/treeview.h"

#include <QPushButton>
#include <QFrame>
#include <QAction>
#include <QApplication>
#include <QDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTextBrowser>
#include <QTimer>
#include <QToolButton>

using namespace flaci;
using namespace flaci::gui;

class TestGrammarEditor : public QObject {
    Q_OBJECT
private slots:
    void initTestCase()
    {
        QVERIFY(m_directory.isValid());
        Storage::instance().setFile(m_directory.filePath(QStringLiteral("storage.json")));
        applyTheme();
        I18n::instance().setLanguage(QStringLiteral("EN"));
    }

    void init()
    {
        m_module.reset(createGrammarsModule(nullptr));
        m_module->resize(1200, 736);
        m_module->show();
    }
    void cleanup() { m_module.reset(); }

    void editDeriveSaveAndReload()
    {
        const QString id = create(QStringLiteral("Editing"));
        GrammarEditor *editor = open(id);
        auto *text = editor->findChild<GrammarTextEdit *>();
        text->selectAll();
        QTest::keyClicks(text, QStringLiteral("S -> a S b |"));
        QVERIFY(!editor->document().isValid());
        QVERIFY(editor->findChild<QLabel *>(QStringLiteral("parseStatus"))->text().startsWith(QLatin1String("Parse error")));
        text->insertPlainText(QStringLiteral(" ε"));
        QCOMPARE(text->toPlainText(), QStringLiteral("S -> a S b | EPSILON"));
        QVERIFY(editor->document().isValid());

        auto *word = editor->findChild<QLineEdit *>(QStringLiteral("word"));
        QTest::keyClicks(word, QStringLiteral("aabb"));
        QTest::keyClick(word, Qt::Key_Return);
        QVERIFY(editor->document().hasTrees());
        QCOMPARE(editor->document().steps().size(), 4);
        button(editor, "step")->click();
        QCOMPARE(editor->document().steps().size(), 1);
        button(editor, "step")->click();
        QCOMPARE(editor->document().steps().size(), 2);
        button(editor, "derivationList")->click();
        QVERIFY(editor->findChild<QTextBrowser *>(QStringLiteral("sententialForms"))->toPlainText().contains(
            QStringLiteral("a S b")));
        button(editor, "direction")->click();
        QVERIFY(editor->document().isRightmost());
        grab("derivation.png");

        QTRY_VERIFY_WITH_TIMEOUT(stored(id).json.contains(QLatin1String("aabb")), 3000); // delayed saving
        const QJsonObject json = QJsonDocument::fromJson(stored(id).json.toUtf8()).object();
        QCOMPARE(json.value("inputText").toString(), QStringLiteral("S -> a S b | EPSILON"));
        QCOMPARE(json.value("lastInput").toArray(), QJsonArray{QStringLiteral("aabb")});
        QCOMPARE(json.value("bnf").toArray().size(), 1);
        QCOMPARE(stored(id).text("GrammarText"), QStringLiteral("S -> a S b | EPSILON"));

        init();
        editor = open(id);
        QCOMPARE(editor->findChild<GrammarTextEdit *>()->toPlainText(), QStringLiteral("S -> a S b | EPSILON"));
        QTRY_VERIFY(editor->document().hasTrees()); // derived again after loading
    }

    void wordOutsideTheLanguage()
    {
        GrammarEditor *editor = open(create(QStringLiteral("Reject"), QStringLiteral("S -> a")));
        QTest::keyClicks(editor->findChild<QLineEdit *>(QStringLiteral("word")), QStringLiteral("aa"));
        const QString message = duringDialog([&] { button(editor, "derive")->click(); });
        QVERIFY2(message.contains(QLatin1String("could not be derived")), qPrintable(message));
        QVERIFY(!editor->document().hasTrees());
        QVERIFY(duringDialog([&] { button(editor, "step")->click(); }).contains(QLatin1String("could not be derived")));
    }

    void ambiguousWordUsesLalr()
    {
        GrammarEditor *editor = open(create(QStringLiteral("Loop"), QStringLiteral("S -> S S | a | EPSILON")));
        QTest::keyClicks(editor->findChild<QLineEdit *>(QStringLiteral("word")), QStringLiteral("aa"));
        const QString message = duringDialog([&] { button(editor, "derive")->click(); });
        QVERIFY2(message.contains(QLatin1String("possibly infinitely many")), qPrintable(message));
        QVERIFY(editor->document().hasTrees() && editor->document().hasTooManyTrees());
    }

    void transformationsAndUndo()
    {
        const QString source = QStringLiteral("S -> S a | b");
        GrammarEditor *editor = open(create(QStringLiteral("Transform"), source));
        trigger(editor, "transform", "KFGEDIT.TRANSFORM.REMOVELEFTREC");
        QTRY_COMPARE(editor->document().text(), removeLeftRecursionGrammar(source));
        QCOMPARE(editor->findChild<GrammarTextEdit *>()->toPlainText(), editor->document().text());
        button(editor, "undo")->click();
        QCOMPARE(editor->document().text(), source);
        QVERIFY(!button(editor, "undo")->isEnabled());
        button(editor, "redo")->click();
        QCOMPARE(editor->document().text(), removeLeftRecursionGrammar(source));
    }

    void checks()
    {
        GrammarEditor *editor = open(create(QStringLiteral("Checks"), QStringLiteral("S -> a S | b")));
        QVERIFY(duringDialog([&] { trigger(editor, "check", "KFGEDIT.TRANSFORM.ISREGULAR"); })
                    .contains(QLatin1String("right-linear")));
        const QString table = duringDialog([&] { trigger(editor, "check", "KFGEDIT.TRANSFORM.CHECKLL1"); });
        QVERIFY2(table.contains(QLatin1String("Requirement 1 fulfilled")), qPrintable(table));
        QVERIFY(duringDialog([&] { button(editor, "fullGrammar")->click(); }).contains(QLatin1String("N = {S}")));
    }

    void conversions()
    {
        GrammarEditor *editor = open(create(QStringLiteral("Convert"), QStringLiteral("S -> a S | b")));
        QSignalSpy opened(&Navigator::instance(), &Navigator::requested);
        for (const auto &[key, type] : {std::pair("KFGEDIT.CONVERT.TONEA", "NEA"), std::pair("KFGEDIT.CONVERT.TONKA", "NKA")}) {
            opened.clear();
            trigger(editor, "convert", key);
            QTRY_COMPARE(opened.size(), 1);
            Item item;
            QVERIFY(ItemStore::automata().find(opened[0][1].toString(), item));
            QCOMPARE(item.text("Type"), QLatin1String(type));
            QVERIFY(!Automaton::fromJsonString(item.json).states.isEmpty());
        }
        const QString message = duringDialog([&] { trigger(editor, "convert", "KFGEDIT.CONVERT.TOREGEX"); });
        QVERIFY2(message.contains(QLatin1String("a*b")), qPrintable(message));
    }

    void renameNonterminal()
    {
        GrammarEditor *editor = open(create(QStringLiteral("Rename"), QStringLiteral("S -> a S | A\nA -> b")));
        QTimer::singleShot(0, this, [] {
            QWidget *dialog = QApplication::activeModalWidget();
            dialog->findChild<QLineEdit *>()->setText(QStringLiteral(" Start "));
            qobject_cast<QDialog *>(dialog)->accept();
        });
        button(editor, "rename")->click();
        QCOMPARE(editor->document().text(), QStringLiteral("Start -> a Start | A \nA     -> b \n"));
    }

    /// The panel with the elements that can be added to the selected alternative.
    void addPanel()
    {
        const QString id = create(QStringLiteral("Diagram"), QStringLiteral("S -> a S b | c"));
        GrammarEditor *editor = open(id);
        button(editor, "mode")->click();
        QVERIFY(!editor->isTextMode());
        auto *diagram = editor->findChild<RuleDiagram *>();
        QTest::qWait(50);
        const auto text = [editor] { return editor->document().text().simplified(); };

        diagram->setSelection({0, 1});
        diagram->showAddPanel({200, 200});
        auto *panel = diagram->findChild<QFrame *>(QStringLiteral("addPanel"));
        QVERIFY(panel && panel->isVisible());
        QTest::mouseClick(panel, Qt::LeftButton, {}, {20, 45}); // the first terminal
        QCOMPARE(text(), QStringLiteral("S -> a S b | c a"));
        for (QPushButton *add : panel->findChildren<QPushButton *>())
            if (add->isVisible() && add->text().contains(T("KFGEDIT.NEWNONTERMINAL"))) {
                add->click();
                break;
            }
        diagram->commitEditing();
        QCOMPARE(diagram->rules().size(), 2);
        QCOMPARE(text(), QStringLiteral("S -> a S b | c a N1 N1 -> EPSILON"));
        for (QToolButton *close : panel->findChildren<QToolButton *>())
            close->click();
        QVERIFY(!panel->isVisible());
    }

    void diagramMode()
    {
        const QString id = create(QStringLiteral("Diagram"), QStringLiteral("S -> a S b | c\nA -> d"));
        GrammarEditor *editor = open(id);
        button(editor, "mode")->click();
        QVERIFY(!editor->isTextMode());
        auto *diagram = editor->findChild<RuleDiagram *>();
        QTest::qWait(50);
        const auto text = [editor] { return editor->document().text().simplified(); };

        // selection
        click(diagram, {0, 0, 1});
        QCOMPARE(diagram->selection(), (RuleSelection{0, 0, 1}));
        QCOMPARE(diagram->selectedAlternativeText(), QStringLiteral("S -> a S b"));
        grab("selection.png");
        QTest::keyClick(diagram->widget(), Qt::Key_Delete);
        QCOMPARE(text(), QStringLiteral("S -> a b | c A -> d"));

        // elements, alternatives and rules are moved with the mouse
        drag(diagram, diagram->rectOf({0, 0, 1}).center(), diagram->rectOf({1, 0, 0}).center() + QPointF(-8, 0));
        QCOMPARE(text(), QStringLiteral("S -> a | c A -> b d"));
        QCOMPARE(diagram->selection(), (RuleSelection{1, 0, 0}));
        const QRectF second = diagram->rectOf({0, 1});
        drag(diagram, second.topRight() + QPointF(-15, 8), diagram->rectOf({0, 0}).topRight() + QPointF(-15, 4));
        QCOMPARE(text(), QStringLiteral("S -> c | a A -> b d"));
        drag(diagram, diagram->rectOf({1}).topLeft() + QPointF(60, 5), QPointF(80, 5));
        QCOMPARE(text(), QStringLiteral("A -> b d S -> c | a"));

        diagram->showAddPanel({300, 300});
        grab("diagram.png");

        // typing a terminal and a rule name
        click(diagram, {0, 0, 0});
        auto *name = diagram->findChild<QLineEdit *>(QStringLiteral("nameEditor"));
        QVERIFY(name->isVisible());
        name->selectAll();
        QTest::keyClicks(name, QStringLiteral("x y"));
        QTest::keyClick(name, Qt::Key_Return);
        QVERIFY(!name->isVisible());
        QCOMPARE(text(), QStringLiteral("A -> 'x y' d S -> c | a"));
        diagram->addElement({1, 1}, {QStringLiteral("A"), true});
        QTest::mouseClick(diagram->widget(), Qt::LeftButton, {}, (diagram->rectOf({0}).topLeft() + QPointF(20, 20)).toPoint());
        QVERIFY(name->isVisible());
        name->selectAll();
        QTest::keyClicks(name, QStringLiteral("Bc"));
        diagram->commitEditing();
        QCOMPARE(text(), QStringLiteral("Bc -> 'x y' d S -> c | a Bc"));

        diagram->addAlternative(0);
        QCOMPARE(text(), QStringLiteral("Bc -> 'x y' d | EPSILON S -> c | a Bc"));
        QCOMPARE(diagram->addRule(), QStringLiteral("N1"));
        diagram->commitEditing();
        diagram->setSelection({0});
        diagram->removeSelected();
        QCOMPARE(text(), QStringLiteral("S -> c | a N1 -> EPSILON"));
        button(editor, "undo")->click();
        QCOMPARE(diagram->rules().size(), 3);
        QCOMPARE(diagram->rules()[0].name, QStringLiteral("Bc"));

        button(editor, "mode")->click();
        QVERIFY(editor->isTextMode());
        QCOMPARE(editor->findChild<GrammarTextEdit *>()->toPlainText(), editor->document().text());
        m_module->saveAll();
        QVERIFY(stored(id).text("GrammarText").contains(QLatin1String("Bc")));
    }

    void diagramKeepsInvalidText()
    {
        GrammarEditor *editor = open(create(QStringLiteral("Invalid"), QStringLiteral("S -> a |")));
        QVERIFY(!duringDialog([&] { button(editor, "mode")->click(); }).isEmpty());
        QVERIFY(editor->isTextMode());
        QCOMPARE(editor->document().text(), QStringLiteral("S -> a |"));
    }

    void images()
    {
        const QList<Rule> rules = parseBNF(QStringLiteral("S -> a S b | EPSILON")).rules;
        const QImage image = RuleDiagram::toImage(rules, true, 2);
        QCOMPARE(image.size(), (RuleDiagram::sizeOf(rules, true) * 2).toSize());
        QCOMPARE(image.pixelColor(1, 1), QColor(Qt::white));
        QCOMPARE(image.pixelColor(60, 50), QColor(0xF3, 0xD9, 0xFB));
        save(image, QStringLiteral("syntax_export.png"));

        GrammarEditor *editor = open(create(QStringLiteral("Images"), QStringLiteral("S -> a S b | EPSILON")));
        QTest::keyClicks(editor->findChild<QLineEdit *>(QStringLiteral("word")), QStringLiteral("aabb"));
        button(editor, "derive")->click();
        const QImage tree = treeImage(editor->document().tree(), 2);
        QVERIFY(tree.width() > 400 && tree.height() > 200);
        save(tree, QStringLiteral("tree_export.png"));
        button(editor, "derivationList")->click();
        m_module->resize(760, 560);
        grab("narrow.png");
    }

    void randomWordAndHistory()
    {
        GrammarEditor *editor = open(create(QStringLiteral("Random"), QStringLiteral("S -> a S | b")));
        for (int i = 0; i < 15; ++i) {
            button(editor, "randomWord")->click();
            button(editor, "derive")->click(); // a dialog would block the test
            QVERIFY(editor->document().hasTrees());
        }
        QVERIFY(editor->document().lastWords().size() <= 10);
        I18n::instance().setLanguage(QStringLiteral("DE"));
        m_module->retranslate();
        QCOMPARE(button(editor, "undo")->toolTip(), T("UNDO"));
        I18n::instance().setLanguage(QStringLiteral("EN"));
    }

private:
    QString create(const QString &name, const QString &text = {})
    {
        Item item;
        item.name = name;
        item.json = QString::fromUtf8(QJsonDocument(QJsonObject{{QStringLiteral("inputText"), text}}).toJson());
        item.setText("Language", QStringLiteral("L"));
        return ItemStore::grammars().add(item).id;
    }
    GrammarEditor *open(const QString &id)
    {
        m_module->openItem(id);
        return m_module->findChild<GrammarEditor *>();
    }
    static Item stored(const QString &id)
    {
        Item item;
        ItemStore::grammars().find(id, item);
        return item;
    }
    static QToolButton *button(GrammarEditor *editor, const char *name)
    {
        return editor->findChild<QToolButton *>(QLatin1String(name));
    }
    /// Chooses an entry of a menu of the tool bar.
    static void trigger(GrammarEditor *editor, const char *menuButton, const char *key)
    {
        QMenu *menu = button(editor, menuButton)->menu();
        emit menu->aboutToShow();
        for (QAction *action : menu->actions()) {
            if (action->data().toString() == QLatin1String(key)) {
                action->trigger();
                return;
            }
        }
        QFAIL(key);
    }
    /// Runs the action, closes the modal dialog it opens and returns the texts of the dialog.
    static QString duringDialog(const std::function<void()> &action)
    {
        QString text;
        QTimer timer;
        connect(&timer, &QTimer::timeout, [&text] {
            QWidget *dialog = QApplication::activeModalWidget();
            if (!dialog)
                return;
            save(dialog->grab().toImage(), QStringLiteral("dialog%1.png").arg(++s_dialogs));
            for (const QLabel *label : dialog->findChildren<QLabel *>())
                text += label->text() + QLatin1Char('\n');
            for (const QTextBrowser *browser : dialog->findChildren<QTextBrowser *>())
                text += browser->toPlainText() + QLatin1Char('\n');
            qobject_cast<QDialog *>(dialog)->accept();
        });
        timer.start(10);
        action();
        return text;
    }
    /// Saves a picture if FLACI_SCREENSHOTS names a directory.
    static void save(const QImage &image, const QString &name)
    {
        const QString directory = qEnvironmentVariable("FLACI_SCREENSHOTS");
        if (!directory.isEmpty())
            image.save(directory + QLatin1Char('/') + name);
    }
    void grab(const char *name)
    {
        QTest::qWait(50);
        save(m_module->grab().toImage(), QLatin1String(name));
    }
    static void click(RuleDiagram *diagram, const RuleSelection &item)
    {
        QTest::mouseClick(diagram->widget(), Qt::LeftButton, {}, diagram->rectOf(item).center().toPoint());
    }
    static void drag(RuleDiagram *diagram, const QPointF &from, const QPointF &to)
    {
        QWidget *canvas = diagram->widget();
        const auto move = [canvas](const QPointF &position) {
            QMouseEvent event(QEvent::MouseMove, position, canvas->mapToGlobal(position), Qt::NoButton, Qt::LeftButton, {});
            QApplication::sendEvent(canvas, &event);
        };
        QTest::mousePress(canvas, Qt::LeftButton, {}, from.toPoint());
        move((from + to) / 2);
        move(to);
        save(canvas->grab().toImage(), QStringLiteral("drag.png"));
        QTest::mouseRelease(canvas, Qt::LeftButton, {}, to.toPoint());
    }

    static inline int s_dialogs = 0;
    QTemporaryDir m_directory;
    std::unique_ptr<Module> m_module;
};

QTEST_MAIN(TestGrammarEditor)
#include "test_grammareditor.moc"
