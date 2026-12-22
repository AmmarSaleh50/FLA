#include "core/i18n.h"
#include "core/storage.h"
#include "gui/module.h"
#include "gui/theme.h"
#include "modules/languages/tokenflow.h"
#include "modules/languages/words.h"

#include <QElapsedTimer>
#include <QLineEdit>
#include <QRadioButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTest>

using namespace flaci;
using namespace flaci::gui;

class TestLanguages : public QObject {
    Q_OBJECT
private slots:
    void initTestCase()
    {
        QVERIFY(m_directory.isValid());
        Storage::instance().setFile(m_directory.filePath(QStringLiteral("storage.json")));
        applyTheme();
        I18n::instance().setLanguage(QStringLiteral("EN"));
    }

    void enumeration()
    {
        const QStringList ab{QStringLiteral("a"), QStringLiteral("b")};
        QCOMPARE(text(wordsAfter(ab, {}, 7)), QStringLiteral("a b aa ab ba bb aaa"));
        QCOMPARE(text(wordsAfter(ab, {QStringLiteral("b"), QStringLiteral("b")}, 1)), QStringLiteral("aaa"));
        QVERIFY(wordLess({QStringLiteral("b"), QStringLiteral("a")}, {QStringLiteral("b")}, {QStringLiteral("a")}));
    }

    /// The filters have to select exactly the words found by checking all words.
    void filters()
    {
        const QStringList abc{QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")};
        const Word part{QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("a")};
        QList<Word> all{Word()};
        all += wordsAfter(abc, {}, 1092); // all words up to length 6
        const auto check = [&](const LanguageFilter &filter, auto accepts) {
            QList<Word> expected;
            for (const Word &word : std::as_const(all))
                if (accepts(word))
                    expected.append(word);
            const int count = int(std::min<qsizetype>(expected.size(), 60));
            const WordList list = enumerateWords(abc, count, filter);
            QCOMPARE(list.words, expected.mid(0, count));
            QCOMPARE(list.hasMore, filter.kind != LanguageFilter::MaximumLength || expected.size() > count);
        };
        check({LanguageFilter::StartsWith, abc[1], {}, 0, {}},
              [&](const Word &w) { return !w.isEmpty() && w[0] == abc[1]; });
        check({LanguageFilter::MaximumLength, {}, {}, 2, {}}, [](const Word &w) { return w.size() <= 2; });
        check({LanguageFilter::Contains, {}, {}, 0, part},
              [&](const Word &w) { return w.join(QString()).contains(part.join(QString())); });
        check({LanguageFilter::Contains, {}, {}, 0, {}}, [](const Word &) { return true; });
        check({LanguageFilter::SameAmount, abc[0], abc[2], 0, {}},
              [&](const Word &w) { return w.count(abc[0]) == w.count(abc[2]); });
    }

    /// The original has to build all shorter words first, which is impossible here.
    void longPartOverLargeAlphabet()
    {
        QStringList letters;
        for (char c = 'a'; c <= 'z'; ++c)
            letters.append(QString(QLatin1Char(c)));
        LanguageFilter filter;
        filter.kind = LanguageFilter::Contains;
        filter.part = {QStringLiteral("z"), QStringLiteral("e"), QStringLiteral("b"), QStringLiteral("r"),
                       QStringLiteral("a"), QStringLiteral("s")};
        QElapsedTimer timer;
        timer.start();
        const WordList list = enumerateWords(letters, 30, filter);
        QCOMPARE(list.words.size(), 30);
        QCOMPARE(list.words[0], filter.part);
        QCOMPARE(list.words[1].join(QString()), QStringLiteral("azebras"));
        QVERIFY(timer.elapsed() < 2000);
    }

    void module()
    {
        std::unique_ptr<Module> module(createLanguagesModule(nullptr));
        module->resize(1200, 736);
        module->show();
        auto *tabs = module->findChild<QTabWidget *>(QStringLiteral("languageTabs"));
        QVERIFY(tabs);
        grab(*module, "languages_alphabet.png");

        tabs->setCurrentIndex(1);
        QTest::qWait(50);
        auto *alphabet = module->findChild<TokenFlow *>(QStringLiteral("wordAlphabet"));
        QVERIFY(alphabet);
        // the first characters follow "Alphabet A = {"
        clickFirst(alphabet);
        clickFirst(alphabet);
        grab(*module, "languages_word.png");

        tabs->setCurrentIndex(3);
        QTest::qWait(50);
        auto *source = module->findChild<TokenFlow *>(QStringLiteral("languageSource"));
        QVERIFY(source);
        clickFirst(source);
        for (QRadioButton *radio : tabs->currentWidget()->findChildren<QRadioButton *>())
            if (radio->isVisibleTo(tabs))
                radio->click();
        grab(*module, "languages_language.png");
        auto *area = qobject_cast<QScrollArea *>(tabs->currentWidget());
        QVERIFY(area);
        area->verticalScrollBar()->setValue(area->verticalScrollBar()->maximum());
        grab(*module, "languages_filters.png");
        module->retranslate();
    }

private:
    static QString text(const QList<Word> &words)
    {
        QStringList result;
        for (const Word &word : words)
            result.append(word.join(QString()));
        return result.join(QLatin1Char(' '));
    }
    /// Clicks the first position at which the flow offers an action.
    static void clickFirst(TokenFlow *flow)
    {
        for (int y = 16; y < flow->height(); y += 32) {
            for (int x = 2; x < flow->width(); x += 4) {
                QTest::mouseMove(flow, {x, y});
                QCoreApplication::processEvents();
                if (flow->cursor().shape() == Qt::PointingHandCursor) {
                    QTest::mouseClick(flow, Qt::LeftButton, {}, {x, y});
                    return;
                }
            }
        }
        QFAIL("nothing to click");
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

QTEST_MAIN(TestLanguages)
#include "test_languages.moc"
