// Accounts, synchronisation, public collection, publishing and web links with a stand-in for the server.
#include "app/accountdialogs.h"
#include "app/mainwindow.h"
#include "core/account.h"
#include "core/api.h"
#include "core/i18n.h"
#include "core/sync.h"
#include "fakeserver.h"
#include "gui/documentmodule.h"
#include "gui/sharing.h"
#include "gui/theme.h"
#include "modules/compilers/diagrameditor.h"

#include <QApplication>
#include <QClipboard>
#include <QDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QRadioButton>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolButton>

using namespace flaci;
using namespace flaci::gui;

class TestOnline : public QObject {
    Q_OBJECT
private slots:
    void init()
    {
        m_directory = std::make_unique<QTemporaryDir>();
        Storage::instance().setFile(m_directory->filePath("storage.json"));
        applyTheme();
        I18n::instance().setLanguage("EN");
        m_server = std::make_unique<FakeServer>();
        Api::instance().setServer(m_server->address());
        m_window = std::make_unique<MainWindow>();
        m_window->show();
    }
    void cleanup()
    {
        if (Account::instance().isLoggedIn())
            Account::instance().logout();
        QTest::qWait(50);
        m_window.reset();
        m_server.reset();
    }

    void addresses()
    {
        QCOMPARE(parseWeblink("https://flaci.com/Aig95pimz")->guid, "ig95pimz");
        QCOMPARE(parseWeblink("flaci.com/G15")->storageKey, ItemStore::grammars().key());
        QCOMPARE(parseWeblink(" https://www.flaci.com/Thhep61gr/ ")->storageKey, ItemStore::diagrams().key());
        QVERIFY(!parseWeblink("https://flaci.com/c2749gx.js"));
        QVERIFY(!parseWeblink("https://example.com/A1"));
        QVERIFY(!parseWeblink("file.json"));
    }

    void registerUploadsEverything()
    {
        const Item automaton = addAutomaton("first");
        const Item grammar = ItemStore::grammars().add(grammarItem());
        const Item compiler = ItemStore::compilers().add(compilerItem());
        const Item diagram = ItemStore::diagrams().add(diagramItem(compiler.id));
        QCOMPARE(m_server->requests.size(), 0); // nothing leaves the computer without an account
        m_window->showModule(ModuleId::Automata)->openItem(automaton.id);

        // wrong input keeps the dialog open
        QString mismatch, badEmail;
        whenOpen("loginDialog", [&](QDialog &login) {
            whenOpen("registerDialog", [&](QDialog &dialog) {
                fill(dialog, {{"NAME", "Ada"}, {"SURNAME", "L"}, {"EMAIL", "ada"}, {"PASSWORD", "secret"},
                              {"PASSWORDREPEAT", "other"}});
                button(dialog, "ok")->click();
                mismatch = dialog.findChild<QLabel *>("error")->text();
                fill(dialog, {{"PASSWORDREPEAT", "secret"}});
                button(dialog, "ok")->click();
                badEmail = dialog.findChild<QLabel *>("error")->text();
                grab(dialog, "online_register.png");
                fill(dialog, {{"EMAIL", "ada@example.org"}});
                button(dialog, "ok")->click();
            });
            button(login, "register")->click();
        });
        accountButton()->click();
        QCOMPARE(mismatch, T("ERRORS.PASSWORDSNOMATCH"));
        QCOMPARE(badEmail, T("ERRORS.INVALIDEMAIL"));
        QVERIFY(Account::instance().isLoggedIn());
        QCOMPARE(accountButton()->text(), "Ada");

        for (const char *kind : {"Automaton", "Grammar", "TDiagram", "Compiler"})
            QCOMPARE(m_server->items[kind].size(), 1);
        QCOMPARE(m_server->items["Grammar"].first()["GrammarText"].toString(), grammar.text("GrammarText"));
        QCOMPARE(m_server->items["Automaton"].first()["Type"].toString(), "DEA");
        const QString compilerId = m_server->items["Compiler"].firstKey();
        QCOMPARE(sourceOf(m_server->items["TDiagram"].first()["JSON"].toString()), compilerId);
        QCOMPARE(sourceOf(ItemStore::diagrams().items().constFirst().json), compilerId);
        // the open tab now belongs to the item at the server
        const QString id = m_server->items["Automaton"].firstKey();
        QCOMPARE(ItemStore::automata().items().size(), 1);
        QCOMPARE(ItemStore::automata().items().constFirst().id, id);
        QCOMPARE(currentEditor(ModuleId::Automata)->item().id, id);
    }

    void resetPassword()
    {
        Account::instance().registerUser("ada+1@example.org", "forgotten", "Ada", "L");
        const QString salt = Account::instance().user().salt, id = Account::instance().user().id;
        Account::instance().logout();
        QVERIFY(isResetLink("https://flaci.com/resetPassword?email=a@b.de&GUID=1"));
        QVERIFY(!isResetLink("https://example.com/resetPassword?email=a@b.de&GUID=1"));
        QVERIFY(!isResetLink("https://flaci.com/G15"));
        QString mismatch, shortPassword, wrong;
        // from the login dialog: request the email, close the hint, paste the link
        whenOpen("loginDialog", [&](QDialog &login) {
            whenOpen("forgotDialog", [&](QDialog &dialog) {
                fill(dialog, {{"EMAIL", "ada+1@example.org"}});
                whenAnyOpen([](QDialog &hint) { hint.accept(); }, &dialog);
                whenOpen("resetDialog", [&](QDialog &reset) {
                    const auto attempt = [&](const QString &guid, const QString &first, const QString &second) {
                        fill(reset, {{"RESETLINK", "https://flaci.com/resetPassword?email=ada+1@example.org&GUID=" + guid},
                                     {"NEWPASSWORD", first}, {"PASSWORDREPEAT", second}});
                        button(reset, "ok")->click();
                        return reset.findChild<QLabel *>("error")->text();
                    };
                    mismatch = attempt(salt, "remember", "other");
                    shortPassword = attempt(salt, "abc", "abc");
                    wrong = attempt("0", "remember", "remember");
                    grab(reset, "online_reset.png");
                    attempt(salt, "remember", "remember");
                }, 400);
                button(dialog, "ok")->click();
            });
            button(login, "forgot")->click();
        });
        accountButton()->click();
        QCOMPARE(mismatch, T("ERRORS.PASSWORDSNOMATCH"));
        QCOMPARE(shortPassword, T("ERRORS.PASSWORDTOOSHORT"));
        QCOMPARE(wrong, T("ERRORS.LOGINFAILED"));
        QVERIFY(Account::instance().isLoggedIn());
        QCOMPARE(m_server->passwords[id], "remember");
    }

    void changesReachTheServer()
    {
        login();
        const Item item = addAutomaton("one");
        QVERIFY(!isLocalId(item.id));
        QVERIFY(!item.guid().isEmpty());
        Item changed = item;
        changed.name = "two";
        ItemStore::automata().update(changed);
        QTRY_COMPARE(m_server->items["Automaton"][item.id]["Name"].toString(), "two");
        QTRY_VERIFY(!Sync::isPending(ItemStore::automata().key(), item.id));
        ItemStore::automata().remove(item.id);
        QTRY_VERIFY(m_server->items["Automaton"].isEmpty());
    }

    void nothingIsLostWithoutConnection()
    {
        login();
        const Item kept = addAutomaton("kept");
        const Item deleted = addAutomaton("deleted");
        m_server->isDown = true;
        const Item added = addAutomaton("added");
        QVERIFY(isLocalId(added.id));
        Item changed = kept;
        changed.name = "changed";
        ItemStore::automata().update(changed);
        ItemStore::automata().remove(deleted.id);
        QVERIFY(!Sync::instance().flush(3000));
        QCOMPARE(m_server->items["Automaton"][kept.id]["Name"].toString(), "kept");
        const auto names = [] {
            QStringList result;
            for (const Item &item : ItemStore::automata().items())
                result.append(item.name);
            result.sort();
            return result;
        };
        // a failed synchronisation changes nothing
        QVERIFY_THROWS_EXCEPTION(Error, Sync::instance().synchronize());
        QCOMPARE(names(), QStringList({"added", "changed"}));

        m_server->isDown = false;
        Sync::instance().synchronize();
        QCOMPARE(names(), QStringList({"added", "changed"}));
        QStringList atServer;
        for (const QJsonObject &item : std::as_const(m_server->items["Automaton"]))
            atServer.append(item["Name"].toString());
        atServer.sort();
        QCOMPARE(atServer, QStringList({"added", "changed"}));
        for (const Item &item : ItemStore::automata().items())
            QVERIFY(!isLocalId(item.id));
    }

    void automaticLogin()
    {
        login();
        const Item item = addAutomaton("mine");
        const QString id = Account::instance().user().id;
        // next start: another computer has added something meanwhile
        QFile::copy(m_directory->filePath("storage.json"), m_directory->filePath("next.json"));
        Account::instance().logout();
        QTest::qWait(50);
        Storage::instance().setFile(m_directory->filePath("next.json"));
        m_server->insert("Automaton", {{"Owner", id}, {"Name", "elsewhere"}, {"Type", "DEA"}, {"JSON", "{}"}});
        QVERIFY(Account::exists());
        // an open dialog is not disturbed
        QDialog dialog;
        dialog.setModal(true);
        dialog.show();
        Account::instance().resume();
        QTRY_VERIFY(Account::instance().isLoggedIn());
        QTest::qWait(200);
        QCOMPARE(ItemStore::automata().items().size(), 1);
        dialog.close();
        QTRY_COMPARE(ItemStore::automata().items().size(), 2);
    }

    void publicCollection()
    {
        m_server->insert("Grammar", {{"Owner", "5"}, {"Name", "Shared"}, {"Language", "S"}, {"Public", "1"},
                                     {"GrammarText", "S -> a S | b"}, {"JSON", "{}"}});
        m_server->insert("Grammar", {{"Owner", "5"}, {"Name", "Private"}, {"JSON", "{}"}});
        m_window->showModule(ModuleId::Grammars);
        int shown = 0;
        whenOpen("collectionDialog", [&](QDialog &dialog) {
            auto *items = dialog.findChild<QListWidget *>("items");
            QTRY_COMPARE(items->count(), 1);
            shown = items->count();
            grab(dialog, "online_collection.png");
            emit items->itemClicked(items->item(0));
        });
        moduleButton(ModuleId::Grammars, "collection")->click();
        QCOMPARE(shown, 1);
        const QList<Item> items = ItemStore::grammars().items();
        QCOMPARE(items.size(), 1);
        QCOMPARE(items[0].name, "Shared");
        QCOMPARE(items[0].text("GrammarText"), "S -> a S | b");
        QCOMPARE(items[0].text("CreatedFrom"), m_server->items["Grammar"].first()["GUID"].toString());
        QVERIFY(items[0].guid().isEmpty()); // an own copy
        QVERIFY(isLocalId(items[0].id));
        QCOMPARE(currentEditor(ModuleId::Grammars)->item().id, items[0].id);

        QString error;
        m_server->isDown = true;
        whenOpen("collectionDialog", [&](QDialog &dialog) {
            QTest::qWait(300);
            for (const QLabel *label : dialog.findChildren<QLabel *>())
                if (label->isVisible() && label->text() == T("ERRORS.SERVERERROR"))
                    error = label->text();
            dialog.reject();
        });
        moduleButton(ModuleId::Grammars, "collection")->click();
        QCOMPARE(error, T("ERRORS.SERVERERROR"));
    }

    void weblinkWithCompilers()
    {
        const QJsonObject compiler = m_server->insert(
            "Compiler", {{"Owner", "5"}, {"Name", "C"}, {"Type", "compiler"}, {"InputLanguage", "A"},
                         {"OutputLanguage", "B"}, {"Generator", ""}, {"JSCode", "var parser;"},
                         {"JSON", compilerItem().json}});
        const QString source = compiler["ID"].toString();
        const QString guid = m_server->insert("TDiagram", {{"Owner", "5"}, {"Name", "D"},
                                                           {"JSON", diagramItem(source).json}})["GUID"].toString();
        const QString address = "https://flaci.com/T" + guid;
        m_window->openWeblink(address);
        QCOMPARE(ItemStore::diagrams().items().size(), 1);
        const QString copied = sourceOf(ItemStore::diagrams().items().constFirst().json);
        QVERIFY(copied != source);
        Item stored;
        QVERIFY(ItemStore::compilers().find(copied, stored));
        QCOMPARE(stored.name, "C");
        QCOMPARE(stored.text("codeParser"), "var parser;");
        QVERIFY(currentEditor(ModuleId::Compilers));

        // the same address again: work continues with the existing copy or with another one
        whenAnyOpen([](QDialog &dialog) { dialog.reject(); });
        m_window->openWeblink(address);
        QCOMPARE(ItemStore::diagrams().items().size(), 1);
        whenAnyOpen([](QDialog &dialog) { dialog.accept(); });
        m_window->openWeblink(address);
        QCOMPARE(ItemStore::diagrams().items().size(), 2);

        QString error;
        whenAnyOpen([&](QDialog &dialog) {
            for (const QLabel *label : dialog.findChildren<QLabel *>())
                error += label->text();
            dialog.accept();
        });
        m_window->openWeblink("https://flaci.com/Anothing");
        QVERIFY(error.contains(T("ERRORS.WEBLINKNOTFOUND")));

        // the server contains items with the same GUID: the published one is opened
        for (const char *name : {"Private", "Published"}) {
            const QString twin = m_server->insert("Grammar", {{"Owner", "5"}, {"Name", name}, {"JSON", "{}"},
                                                              {"Public", QString(name) == "Published" ? "1" : "0"}})["ID"].toString();
            m_server->items["Grammar"][twin]["GUID"] = "twin";
        }
        m_window->openWeblink("https://flaci.com/Gtwin");
        QCOMPARE(ItemStore::grammars().items().size(), 1);
        QCOMPARE(ItemStore::grammars().items().constFirst().name, "Published");

        // without a connection no incomplete copy is made
        m_server->isDown = true;
        whenAnyOpen([](QDialog &dialog) { dialog.accept(); });
        m_window->openWeblink(address);
        QCOMPARE(ItemStore::diagrams().items().size(), 2);
    }

    void compilerAddresses()
    {
        login();
        const QString id = m_server->insert(
            "Compiler", {{"Owner", "5"}, {"Name", "Imported"}, {"Type", "compiler"}, {"InputLanguage", "A"},
                         {"OutputLanguage", "B"}, {"Generator", "LL1"}, {"JSON", compilerItem().json}})["ID"].toString();
        const Item item = ItemStore::diagrams().add(diagramItem(QString()));
        Module *module = m_window->showModule(ModuleId::Compilers);
        module->openItem(item.id);
        auto *editor = qobject_cast<DiagramEditor *>(currentEditor(ModuleId::Compilers));
        QVERIFY(editor);
        editor->diagram().select(1);
        editor->refresh();
        whenOpen("sourceDialog", [&](QDialog &dialog) {
            auto *address = dialog.findChild<QLineEdit *>("compilerAddress");
            address->setFocus();
            QTest::keyClicks(address, "https://flaci.com/c" + id + "gabc.js");
            QVERIFY(dialog.findChild<QRadioButton *>("importSource")->isChecked());
            grab(dialog, "online_import.png");
            button(dialog, "ok")->click();
        });
        QPushButton *select = nullptr;
        for (QPushButton *candidate : editor->findChildren<QPushButton *>())
            if (candidate->text().contains(T("TDIAG.SELECTELEMENT")) && candidate->isEnabled())
                select = candidate;
        QVERIFY(select);
        select->click();
        const tdiag::Element element = *editor->diagram().find(1);
        QCOMPARE(element.name, "Imported");
        QCOMPARE(element.input, "A");
        QCOMPARE(element.generator, "LL1");
        QVERIFY(!element.source.isEmpty());
        QVERIFY(element.source != id); // a copy in the own account
        QCOMPARE(m_server->items["Compiler"][element.source]["Owner"].toString(), Account::instance().user().id);

        // the copy has an address itself
        auto *url = editor->findChild<QLineEdit *>("compilerUrl");
        QVERIFY(url->isVisible());
        QCOMPARE(url->text(), "https://flaci.com/c" + element.source + "g" + item.guid() + ".js");
        whenAnyOpen([](QDialog &dialog) { dialog.accept(); });
        editor->findChild<QToolButton *>("copyCompilerUrl")->click();
        QCOMPARE(QApplication::clipboard()->text(), url->text());
        grab(*m_window, "online_compiler.png");

        tdiag::SourceChoice wrong{tdiag::SourceChoice::Import, {}, {}, "https://flaci.com/c99999gx.js"};
        QVERIFY_THROWS_EXCEPTION(Error, editor->diagram().chooseSource(1, wrong));
        wrong.address = "https://example.com/x.js";
        QVERIFY_THROWS_EXCEPTION(Error, editor->diagram().chooseSource(1, wrong));
        QCOMPARE(editor->diagram().find(1)->source, element.source);
    }

    void publishing()
    {
        login();
        const Item item = addAutomaton("mine");
        m_window->showModule(ModuleId::Automata);
        QVERIFY(action("MENULINK"));
        QVERIFY(!action("MENUPUBLISH")); // only for publishers
        QString shown;
        whenOpen("weblinkDialog", [&](QDialog &dialog) {
            shown = dialog.findChild<QLineEdit *>()->text();
            dialog.reject();
        });
        action("MENULINK")->trigger();
        QCOMPARE(shown, "https://flaci.com/A" + item.guid());

        Account::instance().logout();
        m_server->users[0]["Publisher"] = "1";
        Account::instance().login("ada@example.org", "secret");
        QVERIFY(action("MENUPUBLISH"));
        whenOpen("publishDialog", [&](QDialog &dialog) {
            grab(dialog, "online_publish.png");
            button(dialog, "ok")->click();
        });
        action("MENUPUBLISH")->trigger();
        QCOMPARE(m_server->items["Automaton"][item.id]["Public"].toString(), "1");
        QCOMPARE(m_server->requests.constLast().parameters.value("folderid"), "1");
        QTRY_VERIFY(!action("MENUPUBLISH"));
        action("MENUUNPUBLISH")->trigger();
        QCOMPARE(m_server->items["Automaton"][item.id]["Public"].toString(), "0");
    }

    void accountSettings()
    {
        login();
        whenOpen("accountDialog", [&](QDialog &account) {
            grab(account, "online_account.png");
            whenOpen("nameDialog", [&](QDialog &dialog) {
                fill(dialog, {{"NAME", "Grace"}, {"SURNAME", "H"}});
                button(dialog, "ok")->click();
            });
            button(account, "CHANGEPROFILE")->click();
            whenOpen("emailDialog", [&](QDialog &dialog) {
                fill(dialog, {{"EMAIL", "grace@example.org"}});
                button(dialog, "ok")->click();
            });
            button(account, "CHANGEEMAIL")->click();
            whenOpen("passwordDialog", [&](QDialog &dialog) {
                fill(dialog, {{"PASSWORDNOW", "wrong"}, {"PASSWORD", "newsecret"}, {"PASSWORDREPEAT", "newsecret"}});
                button(dialog, "ok")->click();
                QCOMPARE(dialog.findChild<QLabel *>("error")->text(), T("ERRORS.LOGINFAILED"));
                fill(dialog, {{"PASSWORDNOW", "secret"}});
                button(dialog, "ok")->click();
            });
            button(account, "CHANGEPASSWORD")->click();
            account.reject();
        });
        accountButton()->click();
        QCOMPARE(accountButton()->text(), "Grace");
        QCOMPARE(m_server->users[0]["Email"].toString(), "grace@example.org");
        QCOMPARE(m_server->passwords["100"], "newsecret");
        QCOMPARE(Storage::instance().value("salt"), m_server->users[0]["Salt"].toString());
        QVERIFY(Account::exists());

        QString hint;
        Account::instance().logout();
        whenOpen("loginDialog", [&](QDialog &login) {
            fill(login, {{"EMAIL", "grace@example.org"}, {"PASSWORD", "secret"}});
            button(login, "ok")->click();
            QCOMPARE(login.findChild<QLabel *>("error")->text(), T("ERRORS.LOGINFAILED"));
            grab(login, "online_login.png");
            whenOpen("forgotDialog", [&](QDialog &dialog) {
                whenAnyOpen([&](QDialog &message) {
                    for (const QLabel *label : message.findChildren<QLabel *>())
                        hint += label->text();
                    message.accept();
                }, &dialog);
                whenOpen("resetDialog", [](QDialog &reset) { reset.reject(); }, 400);
                button(dialog, "ok")->click();
            });
            button(login, "forgot")->click();
            login.reject();
        });
        accountButton()->click();
        QVERIFY(hint.contains(T("SENDCONFIRM")));
        QVERIFY(!Account::instance().isLoggedIn());
    }

    void logoutKeepsWhatIsNotUploaded()
    {
        login();
        const Item compiler = ItemStore::compilers().add(compilerItem());
        Item diagram = ItemStore::diagrams().add(diagramItem(compiler.id));
        addAutomaton("uploaded");
        m_window->showModule(ModuleId::Automata);
        m_server->isDown = true;
        diagram.name = "changed";
        ItemStore::diagrams().update(diagram);
        logout();
        QVERIFY(!Account::instance().isLoggedIn());
        QVERIFY(!Account::exists());
        QVERIFY(ItemStore::automata().items().isEmpty()); // still at the server
        QCOMPARE(ItemStore::diagrams().items().size(), 1);
        const Item kept = ItemStore::diagrams().items().constFirst();
        QCOMPARE(kept.name, "changed");
        QVERIFY(isLocalId(kept.id));
        Item keptCompiler;
        QVERIFY(ItemStore::compilers().find(sourceOf(kept.json), keptCompiler));
        QVERIFY(isLocalId(keptCompiler.id));

        // somebody else logs in: only the unsaved diagram is added
        m_server->isDown = false;
        Account::instance().registerUser("bob@example.org", "secret", "Bob", "B");
        QVERIFY(ItemStore::automata().items().isEmpty());
        QCOMPARE(ItemStore::diagrams().items().size(), 1);
        QVERIFY(!isLocalId(ItemStore::diagrams().items().constFirst().id));
        logout();
        QVERIFY(ItemStore::diagrams().items().isEmpty());
        Account::instance().login("ada@example.org", "secret");
        QCOMPARE(ItemStore::automata().items().size(), 1);
        QCOMPARE(ItemStore::diagrams().items().constFirst().name, "D");
    }

private:
    static Item grammarItem()
    {
        Item item;
        item.name = "G";
        item.json = "{}";
        item.setText("Language", "L");
        item.setText("GrammarText", "S -> a & b = ä");
        return item;
    }
    static Item compilerItem()
    {
        Item item;
        item.name = "C";
        item.json = R"({"lex":{"rules":[{"name":"a","expression":"a"}]},"bnf":[{"name":"S","rhs":[[[{"name":"a","type":"t"}],"$$ = 1;"]]}]})";
        item.setText("Type", "compiler");
        item.setText("InputLanguage", "A");
        item.setText("OutputLanguage", "B");
        item.setText("Generator", "LALR");
        return item;
    }
    static Item diagramItem(const QString &source)
    {
        Item item;
        item.name = "D";
        item.json = QStringLiteral(R"([{"id":1,"type":"compiler","x":100,"y":100,"name":"C","input":"A","output":"B",)"
                                   R"("written":"TDL","generator":"LALR","source":"%1","code":""}])").arg(source);
        return item;
    }
    static QString sourceOf(const QString &diagram)
    {
        return QJsonDocument::fromJson(diagram.toUtf8())[0]["source"].toString();
    }
    static Item addAutomaton(const QString &name)
    {
        Item item;
        item.name = name;
        item.json = "{}";
        item.setText("Type", "DEA");
        return ItemStore::automata().add(item);
    }
    static void login()
    {
        Account::instance().registerUser("ada@example.org", "secret", "Ada", "L");
        QVERIFY(Account::instance().isLoggedIn());
    }
    void logout()
    {
        whenOpen("accountDialog", [&](QDialog &dialog) { button(dialog, "LOGOUT")->click(); });
        accountButton()->click();
    }

    QToolButton *accountButton() const { return m_window->findChild<QToolButton *>("account"); }
    QToolButton *moduleButton(ModuleId id, const char *name) const
    {
        return m_window->showModule(id)->findChild<QToolButton *>(name);
    }
    DocumentEditor *currentEditor(ModuleId id) const
    {
        for (DocumentEditor *editor : m_window->showModule(id)->findChildren<DocumentEditor *>())
            if (editor->isVisible())
                return editor;
        return nullptr;
    }
    /// Entry in the menu of the first card.
    QAction *action(const char *key) const
    {
        QTest::qWait(20); // replaced cards are deleted
        for (QMenu *menu : m_window->showModule(ModuleId::Automata)->findChildren<QMenu *>())
            for (QAction *action : menu->actions())
                if (action->text() == T(key))
                    return action;
        return nullptr;
    }
    static QPushButton *button(QWidget &widget, const char *name) { return widget.findChild<QPushButton *>(name); }
    static void fill(QWidget &dialog, const QHash<QString, QString> &values)
    {
        for (auto it = values.cbegin(); it != values.cend(); ++it)
            dialog.findChild<QLineEdit *>(it.key())->setText(it.value());
    }
    /// Handles the next dialog with this name. Not while it waits for the server (wait cursor): its event loop could not end
    /// before `action` does.
    static void whenOpen(const QString &name, const std::function<void(QDialog &)> &action, int attempts = 200)
    {
        QTimer::singleShot(20, qApp, [=] {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (dialog && dialog->objectName() == name && !QApplication::overrideCursor())
                action(*dialog);
            else if (attempts > 0)
                whenOpen(name, action, attempts - 1);
        });
    }
    static void whenAnyOpen(const std::function<void(QDialog &)> &action, QWidget *except = nullptr, int attempts = 200)
    {
        QTimer::singleShot(20, qApp, [=] {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (dialog && dialog != except && (!except || dialog->objectName().isEmpty()))
                action(*dialog);
            else if (attempts > 0)
                whenAnyOpen(action, except, attempts - 1);
        });
    }
    static void grab(QWidget &widget, const QString &name)
    {
        const QString directory = qEnvironmentVariable("FLACI_SCREENSHOTS");
        QTest::qWait(50);
        if (!directory.isEmpty())
            widget.grab().save(directory + QLatin1Char('/') + name);
    }

    std::unique_ptr<QTemporaryDir> m_directory;
    std::unique_ptr<FakeServer> m_server;
    std::unique_ptr<MainWindow> m_window;
};

QTEST_MAIN(TestOnline)
#include "test_online.moc"
