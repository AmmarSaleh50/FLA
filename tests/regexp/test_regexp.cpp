#include "core/automaton.h"
#include "core/ea.h"
#include "core/grammar.h"
#include "core/i18n.h"
#include "core/regexconvert.h"
#include "core/storage.h"
#include "gui/module.h"
#include "gui/richtext.h"
#include "gui/theme.h"
#include "modules/regexp/regexsyntax.h"

#include <QEnterEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTest>

using namespace flaci;
using namespace flaci::gui;

class TestRegExp : public QObject {
    Q_OBJECT
private slots:
    void initTestCase()
    {
        QVERIFY(m_directory.isValid());
        Storage::instance().setFile(m_directory.filePath(QStringLiteral("storage.json")));
        applyTheme();
        I18n::instance().setLanguage(QStringLiteral("EN"));
    }

    void randomWordsMatch_data()
    {
        QTest::addColumn<QString>("expression");
        for (const char *expression :
             {"a", "(ab|c)*[x-z]{2,4}d?", "[^a-y]+", "\\d{3}-\\w*", "(a|b)\\1", "x(?:yz){2}", "a|b|", ".{3}\\s\\.",
              "(?:0[1-9]|1[0-2]):[0-5]\\d", "\\x41\\u0042[\\]\\-a]"})
            QTest::newRow(expression) << QString::fromLatin1(expression);
    }
    void randomWordsMatch()
    {
        QFETCH(QString, expression);
        const RegexNode tree = parseRegex(expression);
        const QRegularExpression matcher = lineMatcher(expression);
        QVERIFY(matcher.isValid());
        for (int i = 0; i < 300; ++i) {
            const QString word = randomRegexWord(tree);
            QVERIFY2(matcher.match(word).hasMatch(), qPrintable(word));
        }
        const QStringList words = randomRegexWords(tree);
        QVERIFY(!words.isEmpty() && words.size() <= 5);
        for (qsizetype i = 1; i < words.size(); ++i)
            QVERIFY(words[i - 1].size() <= words[i].size());
    }

    void invalidExpressions()
    {
        for (const char *expression : {"(a", "a)", "[a", "*a", "a{3,1}", "a**", "\\", "(?<a", "[z-a]"})
            QVERIFY_EXCEPTION_THROWN(parseRegex(QString::fromLatin1(expression)), Error);
    }

    /// The texts and examples below the visible area are created after the page is shown.
    void definitionPage()
    {
        Storage::instance().setValue(QStringLiteral("regExpEditInput"), QStringLiteral("(a|b)+"));
        const std::unique_ptr<Module> module(createRegExpModule(nullptr));
        module->resize(1200, 800);
        module->show();
        module->saveAll(); // the second page does not exist yet and must not overwrite anything
        QCOMPARE(Storage::instance().value(QStringLiteral("regExpEditInput")), QStringLiteral("(a|b)+"));
        for (int i = 0; i < 100; ++i) // one part each time
            QCoreApplication::processEvents();
        QCOMPARE(module->findChildren<QLineEdit *>().size(), 10); // examples and tasks
        const auto texts = module->findChildren<RichText *>();
        QVERIFY(texts.size() > 20);
        for (RichText *text : texts)
            QVERIFY(text->height() >= text->heightForWidth(text->width()) || !text->isVisible());
        // text can be selected
        RichText *text = texts.constFirst();
        const int height = text->height();
        QVERIFY(!text->findChild<QLabel *>());
        QEnterEvent enter({5, 5}, {5, 5}, {5, 5});
        QCoreApplication::sendEvent(text, &enter);
        QVERIFY(text->findChild<QLabel *>());
        QCOMPARE(text->findChild<QLabel *>()->text(), text->text());
        QCOMPARE(text->height(), height);
        I18n::instance().setLanguage(QStringLiteral("DE"));
        const QString before = text->text();
        module->retranslate();
        QVERIFY(text->text() != before);
        QCOMPARE(text->findChild<QLabel *>()->text(), text->text());
        I18n::instance().setLanguage(QStringLiteral("EN"));
    }

    void experimentPage()
    {
        std::unique_ptr<Module> module(createRegExpModule(nullptr));
        module->resize(1200, 736);
        module->show();
        module->findChild<QTabWidget *>()->setCurrentIndex(1);
        auto *input = module->findChild<QLineEdit *>(QStringLiteral("expression"));
        auto *second = module->findChild<QLineEdit *>(QStringLiteral("secondExpression"));
        auto *words = module->findChild<QPlainTextEdit *>(QStringLiteral("words"));
        auto *random = module->findChild<QPushButton *>(QStringLiteral("randomWords"));
        auto *comparison = module->findChild<QLabel *>(QStringLiteral("comparison"));
        QVERIFY(input && second && words && random && comparison);

        input->setText(QStringLiteral("(a"));
        module->saveAll();
        QVERIFY(!random->isEnabled());
        input->setText(QStringLiteral("(ab|c)*[x-z]{2,4}"));
        module->saveAll();
        QVERIFY(random->isEnabled());
        QTest::mouseClick(random, Qt::LeftButton);
        const QRegularExpression matcher = lineMatcher(input->text());
        for (const QString &word : words->toPlainText().trimmed().split(QLatin1Char('\n')))
            QVERIFY(matcher.match(word).hasMatch());

        press(*module, "REGEXPEDIT.COMPAREREGEXP");
        second->setText(QStringLiteral("(c|ab)*[xyz][xyz][xyz]?[xyz]?"));
        module->saveAll();
        QCOMPARE(comparison->text(), T("REGEXPEDIT.EQUALREGEXP"));
        grab(*module, "regexp_experiment.png");
        second->setText(QStringLiteral("(c|ab)+[xyz]{2,4}"));
        module->saveAll();
        QCOMPARE(comparison->text(), T("REGEXPEDIT.NOTEQUALREGEXP"));

        // conversions create items that describe the same language
        QSignalSpy opened(&Navigator::instance(), &Navigator::requested);
        press(*module, "REGEXPEDIT.SAVEASNEA");
        QCOMPARE(opened.size(), 1);
        Item item;
        QVERIFY(ItemStore::automata().find(opened.constLast()[1].toString(), item));
        QCOMPARE(item.text("Type"), QStringLiteral("NEA"));
        const Automaton nea = Automaton::fromJsonString(item.json);
        QVERIFY(areRegexEquivalent(eaToRegex(neaToDea(nea)), input->text()));

        press(*module, "REGEXPEDIT.SAVEASGRAMMAR");
        QVERIFY(ItemStore::grammars().find(opened.constLast()[1].toString(), item));
        QVERIFY(!parseBNF(item.text("GrammarText")).rules.isEmpty());
        press(*module, "REGEXPEDIT.SAVEASREGRAMMAR");
        QVERIFY(ItemStore::grammars().find(opened.constLast()[1].toString(), item));
        QVERIFY(isGrammarRegular(item.text("GrammarText")).regular);
        QVERIFY(areRegexEquivalent(eaToRegex(neaToDea(regularGrammarToNEA(item.text("GrammarText")))), input->text()));
        QCOMPARE(opened.size(), 3);
        QCOMPARE(Storage::instance().value(QStringLiteral("regExpEditInput")), input->text());
        module->openItem(QStringLiteral("x+")); // from another module while already open
        QCOMPARE(input->text(), QStringLiteral("x+"));
        QVERIFY(random->isEnabled());
        module->retranslate();
    }

private:
    static void press(Module &module, const char *key)
    {
        for (QPushButton *button : module.findChildren<QPushButton *>()) {
            if (button->text() == T(key)) {
                button->click();
                return;
            }
        }
        QFAIL(key);
    }
    static void grab(QWidget &widget, const char *name)
    {
        const QString directory = qEnvironmentVariable("FLACI_SCREENSHOTS");
        QTest::qWait(50);
        if (!directory.isEmpty())
            widget.grab().save(directory + QLatin1Char('/') + QString::fromLatin1(name));
    }
    QTemporaryDir m_directory;
};

QTEST_MAIN(TestRegExp)
#include "test_regexp.moc"
