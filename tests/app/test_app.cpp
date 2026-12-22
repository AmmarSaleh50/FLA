// The whole program: every module in both languages and the ways from one module to another.
#include "app/appicon.h"
#include "app/mainwindow.h"
#include "app/moduleicons.h"
#include "app/themepicker.h"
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
#include <QCheckBox>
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
        QCOMPARE(colorTheme(), ColorTheme::Classic); // without a choice
        QCOMPARE(currentThemeMode(), ThemeMode::Light);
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
        QCOMPARE(color::Surface(), color::Surface.dark());
        button->click();
        QVERIFY(!isDarkTheme());
        QCOMPARE(m_window->palette().color(QPalette::Window), color::Background.light());
    }

    void colorThemes()
    {
        auto *picker = m_window->findChild<ThemePicker *>();
        QVERIFY(picker);
        const auto press = [picker](const char *name, int index) {
            picker->findChild<QAbstractButton *>(QLatin1String(name) + QString::number(index))->click();
        };
        QSet<QRgb> backgrounds;
        for (ColorTheme theme : AllColorThemes) {
            press("theme", int(theme));
            QCOMPARE(colorTheme(), theme);
            for (ThemeMode mode : {ThemeMode::Light, ThemeMode::Dark}) {
                press("mode", int(mode));
                QCOMPARE(currentThemeMode(), mode);
                QCOMPARE(isDarkTheme(), mode == ThemeMode::Dark);
                backgrounds.insert(m_window->palette().color(QPalette::Window).rgb());
                QVERIFY(contrast(color::Text(), color::Background()) > 7);
                QVERIFY(contrast(color::Primary(), color::Surface()) > 4.5);
                QVERIFY(contrast(color::ToolActive(), color::ToolBar()) > 4.5);
                QVERIFY(contrast(Qt::white, color::Fill()) > 4.5);
                for (const ThemeColor *chalk : {&color::Languages, &color::RegExp, &color::Grammars, &color::Automata,
                                                &color::Compilers, &color::Error, &color::Success, &color::Nonterminal,
                                                &color::Terminal, &color::Epsilon})
                    QVERIFY2(contrast((*chalk)(), color::Background()) > 3, qPrintable((*chalk)().name()));
                for (ModuleId module : AllModules) // the symbols on the tape
                    QVERIFY2(contrast(moduleColor(module).dark(), color::Header()) > 3,
                             qPrintable(moduleColor(module).dark().name()));
                for (ThemeMode other : {ThemeMode::System, ThemeMode::Light, ThemeMode::Dark}) { // drawn text is readable
                    auto *button = picker->findChild<QAbstractButton *>(QStringLiteral("mode%1").arg(int(other)));
                    const QImage picture = button->grab().toImage();
                    const QColor fill = picture.pixelColor(picture.width() / 2, 3);
                    double best = 1;
                    for (int y = 0; y < picture.height(); ++y)
                        for (int x = 10; x < picture.width() - 10; ++x)
                            best = std::max(best, contrast(picture.pixelColor(x, y), fill));
                    QVERIFY2(best > 4.5, qPrintable(QStringLiteral("%1: %2").arg(button->text()).arg(best)));
                }
                grab(*picker, QStringLiteral("picker_%1_%2.png").arg(int(theme)).arg(mode == ThemeMode::Dark ? "dark" : "light"));
                const QString name = QStringLiteral("theme_%1_%2_%3.png").arg(int(theme)).arg(mode == ThemeMode::Dark ? "dark" : "light");
                m_window->showModule(ModuleId::Home);
                grab(*m_window, name.arg("home"));
                m_window->showModule(ModuleId::RegExp);
                grab(*m_window, name.arg("regexp"));
            }
        }
        QCOMPARE(backgrounds.size(), 8);
        grab(*picker, QStringLiteral("theme_picker.png"));
        QCOMPARE(Storage::instance().value(QStringLiteral("colorTheme")), QStringLiteral("arcade"));
        applyTheme(); // as after a restart
        QCOMPARE(colorTheme(), ColorTheme::Arcade);
        press("mode", int(ThemeMode::System));
        applyTheme();
        QCOMPARE(currentThemeMode(), ThemeMode::System);
        press("theme", int(ColorTheme::Classic));
        press("mode", int(ThemeMode::Light));
    }

    void icons()
    {
        auto *picker = m_window->findChild<ThemePicker *>();
        QCOMPARE(QLatin1String(AppIcons[currentAppIcon()].name), QLatin1String("tape")); // without a choice
        QSet<QByteArray> pictures;
        for (int i = 0; i < int(std::size(AppIcons)); ++i) {
            picker->findChild<QAbstractButton *>(QStringLiteral("icon%1").arg(i))->click();
            QCOMPARE(currentAppIcon(), i);
            for (int size : {16, 48, 256}) {
                const QImage shown = m_window->windowIcon().pixmap(QSize(size, size), 1.0).toImage();
                QCOMPARE(shown, appIcon(i).pixmap(QSize(size, size), 1.0).toImage());
                QCOMPARE(shown.pixelColor(size / 2, size / 2).alpha(), 255);
                pictures.insert(QByteArray(reinterpret_cast<const char *>(shown.constBits()), shown.sizeInBytes()));
            }
        }
        QCOMPARE(pictures.size(), 3 * std::size(AppIcons));
        QCOMPARE(Storage::instance().value(QStringLiteral("appIcon")), QStringLiteral("robot"));
        picker->findChild<QAbstractButton *>(QStringLiteral("icon%1").arg(DefaultAppIcon))->click();
        grab(*picker, QStringLiteral("icon_picker.png"));
    }

    /// The start page is an automaton that reads letters.
    void homeReadsLetters()
    {
        const std::pair<Qt::Key, ModuleId> transitions[] = {{Qt::Key_L, ModuleId::Languages},
                                                            {Qt::Key_R, ModuleId::RegExp},
                                                            {Qt::Key_G, ModuleId::Grammars},
                                                            {Qt::Key_A, ModuleId::Automata}};
        for (const auto &[key, id] : transitions) {
            Module *home = m_window->showModule(ModuleId::Home);
            QTest::keyClick(home, Qt::Key_X); // no transition
            QCOMPARE(currentModule(), home);
            QTest::keyClick(home, key);
            QVERIFY(currentModule() != home);
            m_window->showModule(ModuleId::Home);
            QTest::keyClick(home, key, Qt::ShiftModifier); // the capital that is shown
            QVERIFY(currentModule() != home);
            QCOMPARE(currentModule(), m_window->showModule(id));
        }
        Module *home = m_window->showModule(ModuleId::Home);
        home->findChildren<QToolButton *>().at(1)->setFocus();
        QTest::qWait(700);
        grab(*m_window, QStringLiteral("app_home_focus.png"));
    }

    void tape()
    {
        const auto cell = [this](ModuleId id) {
            return m_window->findChild<QToolButton *>(QStringLiteral("cell%1").arg(int(id)));
        };
        cell(ModuleId::Grammars)->click();
        QCOMPARE(currentModule(), m_window->showModule(ModuleId::Grammars));
        const QSize size = m_window->size();
        const int titled = cell(ModuleId::Automata)->width();
        m_window->resize(820, 640);
        QTest::qWait(400);
        QVERIFY(cell(ModuleId::Automata)->width() < titled); // only the symbol is left
        grab(*m_window, QStringLiteral("app_narrow.png"));
        cell(ModuleId::Home)->click();
        QTest::qWait(400);
        grab(*m_window, QStringLiteral("app_narrow_home.png"));
        m_window->resize(size);
    }

    void compilersAreALink()
    {
        QDesktopServices::setUrlHandler(QStringLiteral("https"), this, "opened");
        int questions = 0;
        const auto answer = [&](const QString &choice, bool dontAskAgain = false) { // to the question whether to open it
            QTimer::singleShot(200, this, [&, choice, dontAskAgain] {
                auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                if (!dialog)
                    return;
                for (const QLabel *label : dialog->findChildren<QLabel *>())
                    questions += label->text().contains(CompilersWebsite);
                if (auto *box = dialog->findChild<QCheckBox *>())
                    box->setChecked(dontAskAgain);
                grab(*dialog, QStringLiteral("app_open_website.png"));
                for (QPushButton *button : dialog->findChildren<QPushButton *>())
                    if (button->text() == choice)
                        return button->click();
                dialog->reject();
            });
        };
        Module *home = m_window->showModule(ModuleId::Home);
        const auto clickState = [home] {
            for (QToolButton *button : home->findChildren<QToolButton *>())
                if (button->text().startsWith(T("MODULETDIAG")))
                    button->click();
        };
        answer(T("CANCEL"), true); // is not remembered
        clickState();
        QCOMPARE(questions, 1);
        QVERIFY(m_opened.isEmpty());
        answer(T("OK"));
        clickState();
        QCOMPARE(questions, 2);
        QCOMPARE(m_opened, QList<QUrl>{QUrl(CompilersWebsite)});
        QCOMPARE(currentModule(), home);

        m_window->showModule(ModuleId::Automata);
        auto *cell = m_window->findChild<QToolButton *>(QStringLiteral("cell%1").arg(int(ModuleId::Compilers)));
        QVERIFY(cell);
        answer(T("OK"), true);
        cell->click();
        QCOMPARE(m_opened.size(), 2);
        QCOMPARE(questions, 3);
        cell->click(); // without a question
        QCOMPARE(m_opened.size(), 3);
        QCOMPARE(questions, 3);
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
    /// As defined by WCAG, 1 to 21.
    static double contrast(const QColor &a, const QColor &b)
    {
        const auto luminance = [](const QColor &c) {
            const auto linear = [](double v) { return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
            return 0.2126 * linear(c.redF()) + 0.7152 * linear(c.greenF()) + 0.0722 * linear(c.blueF());
        };
        const double x = luminance(a) + 0.05, y = luminance(b) + 0.05;
        return std::max(x, y) / std::min(x, y);
    }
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
