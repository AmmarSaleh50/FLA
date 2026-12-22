// The whole program: every module in both languages and the ways from one module to another.
#include "app/mainwindow.h"
#include "core/ea.h"
#include "core/i18n.h"
#include "core/regexconvert.h"
#include "core/storage.h"
#include "gui/theme.h"
#include "gui/richtext.h"

#include <QAbstractButton>
#include <QApplication>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialog>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QRegularExpression>
#include <QStackedWidget>
#include <QTabBar>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolButton>

using namespace flaci;
using namespace flaci::gui;

class TestApp : public QObject {
    Q_OBJECT
public slots:
    void opened(const QUrl &address) { m_opened.append(address); }
private slots:
    void initTestCase()
    {
        QVERIFY(m_directory.isValid());
        Storage::instance().setFile(m_directory.filePath(QStringLiteral("storage.json")));
        applyTheme();
        I18n::instance().setLanguage(QStringLiteral("EN"));
        m_window = std::make_unique<MainWindow>();
        m_window->show();
    }
    void cleanupTestCase() { m_window.reset(); }

    void everyModuleInBothLanguages()
    {
        for (const QString &language : {QStringLiteral("DE"), QStringLiteral("EN")}) {
            I18n::instance().setLanguage(language);
            for (ModuleId id : {ModuleId::Home, ModuleId::Languages, ModuleId::RegExp, ModuleId::Grammars,
                                ModuleId::Automata}) {
                m_window->showModule(id);
                checkTexts(*m_window);
                grab(*m_window, QStringLiteral("app_%1_%2.png").arg(language).arg(int(id)));
            }
        }
    }

    void darkMode()
    {
        auto *button = m_window->findChild<QToolButton *>(QStringLiteral("theme"));
        QVERIFY(button);
        setThemeMode(ThemeMode::Light);
        QVERIFY(!isDarkTheme());
        QCOMPARE(button->toolTip(), T("DARKMODE"));
        button->click();
        QVERIFY(isDarkTheme());
        QCOMPARE(button->toolTip(), T("LIGHTMODE"));
        QCOMPARE(Storage::instance().value(QStringLiteral("theme")), QStringLiteral("dark"));
        for (ModuleId id : {ModuleId::Home, ModuleId::Languages, ModuleId::RegExp, ModuleId::Grammars,
                            ModuleId::Automata}) {
            Module *module = m_window->showModule(id);
            grab(*m_window, QStringLiteral("app_dark_%1.png").arg(int(id)));
            // a forgotten colour would leave light areas; most of every page has to be dark
            const QImage image = module->grab().toImage().scaled(100, 100);
            int bright = 0;
            for (int y = 0; y < image.height(); ++y)
                for (int x = 0; x < image.width(); ++x)
                    bright += image.pixelColor(x, y).lightness() > 128;
            QVERIFY2(bright < 1000, qPrintable(QStringLiteral("module %1: %2").arg(int(id)).arg(bright)));
        }
        {
            const LightColors light;
            QCOMPARE(color::Surface(), QColor(Qt::white));
        }
        QCOMPARE(color::Surface(), color::Surface.dark);
        button->click();
        QVERIFY(!isDarkTheme());
        QCOMPARE(m_window->palette().color(QPalette::Window), color::Background.light);
    }

    void compilersAreALink()
    {
        QDesktopServices::setUrlHandler(QStringLiteral("https"), this, "opened");
        Module *home = m_window->showModule(ModuleId::Home);
        for (QToolButton *button : home->findChildren<QToolButton *>())
            if (button->text().startsWith(T("MODULETDIAG")))
                button->click();
        QCOMPARE(m_opened, QList<QUrl>{QUrl(CompilersWebsite)});
        QCOMPARE(currentModule(), home);

        m_window->showModule(ModuleId::Automata);
        for (QMenu *menu : m_window->findChildren<QMenu *>())
            for (QAction *action : menu->actions())
                if (action->text().startsWith(T("MODULETDIAG")))
                    action->trigger();
        QCOMPARE(m_opened.size(), 2);
        QCOMPARE(currentModule(), m_window->showModule(ModuleId::Automata));
        QDesktopServices::unsetUrlHandler(QStringLiteral("https"));
    }

    void about()
    {
        QString text;
        QTimer::singleShot(200, this, [&] {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!dialog)
                return;
            for (const QLabel *label : dialog->findChildren<QLabel *>())
                text += label->text();
            grab(*dialog, QStringLiteral("app_about.png"));
            dialog->reject();
        });
        auto *button = m_window->findChild<QAbstractButton *>(QStringLiteral("about"));
        QVERIFY(button);
        button->click();
        QVERIFY(text.contains(T("ABOUT.FLACITEXT")));
        QVERIFY(text.contains(QStringLiteral("earley-parser-js")));
    }

    void book()
    {
        QString text;
        QTimer::singleShot(200, this, [&] {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!dialog)
                return;
            for (const QLabel *label : dialog->findChildren<QLabel *>())
                text += label->text();
            grab(*dialog, QStringLiteral("app_book.png"));
            dialog->reject();
        });
        m_window->findChild<QAbstractButton *>(QStringLiteral("book"))->click();
        QVERIFY(text.contains(T("BOOK.TITLE")));
        QVERIFY(text.contains(T("BOOK.TARGETTEXT")));
    }

    void translation()
    {
        auto *title = m_window->findChild<QAbstractButton *>(QStringLiteral("about"));
        I18n &i18n = I18n::instance();
        QCOMPARE(i18n.languages(), QStringList({"EN", "DE"}));
        QTimer::singleShot(200, this, [&] {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!dialog)
                return;
            dialog->findChild<QComboBox *>(QStringLiteral("language"))->setCurrentText(QStringLiteral("FR"));
            auto *section = dialog->findChild<QComboBox *>(QStringLiteral("section"));
            auto *table = dialog->findChild<QTableWidget *>(QStringLiteral("texts"));
            const auto enter = [table](const QString &key, const QString &text) {
                for (int row = 0; row < table->rowCount(); ++row)
                    if (table->item(row, 0)->text() == key)
                        table->item(row, 2)->setText(text);
            };
            enter(QStringLiteral("IMPRESS"), QStringLiteral("À propos"));
            section->setCurrentText(QStringLiteral("BOOK"));
            enter(QStringLiteral("BOOK.TITLE"), QStringLiteral("Langages formels"));
            grab(*dialog, QStringLiteral("app_translation.png"));
            dialog->reject();
        });
        for (QMenu *menu : m_window->findChildren<QMenu *>())
            for (QAction *action : menu->actions())
                if (action->text() == T("TRANSLATE")) {
                    action->trigger();
                    break;
                }
        QCOMPARE(i18n.languages(), QStringList({"EN", "DE", "FR"}));
        i18n.setLanguage(QStringLiteral("FR"));
        QCOMPARE(title->toolTip(), QStringLiteral("À propos"));
        QCOMPARE(T("LOGIN"), QStringLiteral("Anmelden")); // German where there is no translation
        const QJsonObject file = QJsonDocument::fromJson(i18n.toJson(QStringLiteral("FR"))).object();
        QCOMPARE(file["BOOK"]["TITLE"].toString(), QStringLiteral("Langages formels"));
        i18n.setText(QStringLiteral("FR"), QStringLiteral("IMPRESS"), QString());
        i18n.setText(QStringLiteral("FR"), QStringLiteral("BOOK.TITLE"), QString());
        i18n.setLanguage(QStringLiteral("EN"));
        QCOMPARE(i18n.languages().size(), 2);
    }

    /// Expression -> automaton -> expression and expression -> grammar.
    void betweenModules()
    {
        const QString expression = QStringLiteral("(ab|c)*d");
        Module *regexp = m_window->showModule(ModuleId::RegExp);
        regexp->openItem(expression);
        press(*regexp, "REGEXPEDIT.SAVEASNEA");
        QCOMPARE(ItemStore::automata().items().size(), 1);
        QCOMPARE(currentModule(), m_window->showModule(ModuleId::Automata));
        QVERIFY(currentTab().contains(expression));
        grab(*m_window, QStringLiteral("app_nea.png"));
        const Automaton nea = Automaton::fromJsonString(ItemStore::automata().items()[0].json);
        QVERIFY(areRegexEquivalent(eaToRegex(neaToDea(nea)), expression));

        m_window->showModule(ModuleId::RegExp);
        press(*regexp, "REGEXPEDIT.SAVEASREGRAMMAR");
        QCOMPARE(ItemStore::grammars().items().size(), 1);
        QCOMPARE(currentModule(), m_window->showModule(ModuleId::Grammars));
        QVERIFY(currentTab().contains(expression));
        checkTexts(*m_window);
        grab(*m_window, QStringLiteral("app_grammar.png"));

        Navigator::instance().open(ModuleId::RegExp, QStringLiteral("a+b"));
        QCOMPARE(currentModule(), regexp);
        QCOMPARE(regexp->findChild<QLineEdit *>(QStringLiteral("expression"))->text(), QStringLiteral("a+b"));
    }

    void languageSwitchWithOpenEditors()
    {
        I18n::instance().setLanguage(QStringLiteral("DE"));
        for (ModuleId id : {ModuleId::Automata, ModuleId::Grammars}) {
            m_window->showModule(id);
            checkTexts(*m_window);
        }
        I18n::instance().setLanguage(QStringLiteral("EN"));
        QVERIFY(m_window->close());
    }

private:
    Module *currentModule() const
    {
        return qobject_cast<Module *>(m_window->findChild<QStackedWidget *>()->currentWidget());
    }
    QString currentTab() const
    {
        auto *tabs = currentModule()->findChild<QTabBar *>();
        return tabs ? tabs->tabText(tabs->currentIndex()).remove(QLatin1Char('&')) : QString();
    }
    /// A text that looks like a key has no translation.
    static void checkTexts(const QWidget &widget)
    {
        static const QRegularExpression key(QStringLiteral("^[A-Z0-9]+(\\.[A-Z0-9]+)+$"));
        for (const QLabel *label : widget.findChildren<QLabel *>())
            QVERIFY2(!key.match(label->text()).hasMatch(), qPrintable(label->text()));
        for (const RichText *text : widget.findChildren<RichText *>())
            QVERIFY2(!key.match(text->text()).hasMatch(), qPrintable(text->text()));
        for (const QAbstractButton *button : widget.findChildren<QAbstractButton *>()) {
            QVERIFY2(!key.match(button->text()).hasMatch(), qPrintable(button->text()));
            QVERIFY2(!key.match(button->toolTip()).hasMatch(), qPrintable(button->toolTip()));
        }
    }
    static void press(QWidget &widget, const char *key)
    {
        for (QPushButton *button : widget.findChildren<QPushButton *>()) {
            if (button->text() == T(key)) {
                button->click();
                return;
            }
        }
        QFAIL(key);
    }
    static void grab(QWidget &widget, const QString &name)
    {
        const QString directory = qEnvironmentVariable("FLACI_SCREENSHOTS");
        QTest::qWait(100);
        if (!directory.isEmpty())
            widget.grab().save(directory + QLatin1Char('/') + name);
    }

    QTemporaryDir m_directory;
    QList<QUrl> m_opened;
    std::unique_ptr<MainWindow> m_window;
};

QTEST_MAIN(TestApp)
#include "test_app.moc"
