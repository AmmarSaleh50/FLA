// Drives the automaton editor like a user: mouse, keyboard, undo, simulation, saving and transformations.
#include "core/ea.h"
#include "core/grammar.h"
#include "core/i18n.h"
#include "core/regexconvert.h"
#include "gui/theme.h"
#include "modules/automata/automatoneditor.h"
#include "modules/automata/canvas.h"
#include "modules/automata/deltatable.h"
#include "modules/automata/painter.h"
#include "modules/automata/popups.h"
#include "modules/automata/simulationplayer.h"
#include "modules/automata/uitools.h"

#include <QAbstractButton>
#include <QApplication>
#include <QAbstractItemView>
#include <QDialog>
#include <QFileDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalSpy>
#include <QSvgRenderer>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>
#include <QTimer>
#include <QToolButton>
#include <memory>

using namespace flaci;
using namespace flaci::automata;

namespace {

/// Closes the next modal dialog with Escape and counts it.
class DialogCloser : public QObject {
public:
    DialogCloser()
    {
        connect(&m_timer, &QTimer::timeout, this, [this] {
            if (auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget())) {
                ++count;
                dialog->reject();
            }
        });
        m_timer.start(20);
    }
    int count = 0;

private:
    QTimer m_timer;
};

/// Collects the texts of modal dialogs and accepts them; file dialogs get the given path.
class DialogAnswerer : public QObject {
public:
    explicit DialogAnswerer(const QString &path)
    {
        connect(&m_timer, &QTimer::timeout, this, [this, path] {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!dialog)
                return;
            if (auto *files = qobject_cast<QFileDialog *>(dialog)) {
                if (auto *name = files->findChild<QLineEdit *>(QStringLiteral("fileNameEdit")))
                    name->setText(path);
                QMetaObject::invokeMethod(files, "accept");
                return;
            }
            for (const QLabel *label : dialog->findChildren<QLabel *>())
                texts.append(label->text());
            for (const QPlainTextEdit *edit : dialog->findChildren<QPlainTextEdit *>())
                texts.append(edit->toPlainText());
            // the list of other automata: choose the first one
            for (QAbstractItemView *list : dialog->findChildren<QAbstractItemView *>())
                if (list->model() && list->model()->rowCount() > 0)
                    list->setCurrentIndex(list->model()->index(0, 0));
            for (QPushButton *button : dialog->findChildren<QPushButton *>()) {
                if (button->text() == T("REGEXPEDIT.OPENIN")) {
                    button->click();
                    return;
                }
            }
            dialog->accept();
        });
        m_timer.start(20);
    }
    QStringList texts;

private:
    QTimer m_timer;
};

/// Words over {a, b} with an odd number of a.
const char OddA[] = R"({"Alphabet":["a","b"],"allowPartial":false,"States":[
  {"ID":1,"Name":"q0","x":100,"y":200,"Start":true,"Final":false,"Radius":30,"Transitions":[
    {"Source":1,"Target":2,"x":50,"y":0,"Labels":["a"]},{"Source":1,"Target":1,"x":0,"y":-150,"Labels":["b"]}]},
  {"ID":2,"Name":"q1","x":300,"y":200,"Start":false,"Final":true,"Radius":30,"Transitions":[
    {"Source":2,"Target":1,"x":50,"y":0,"Labels":["a"]},{"Source":2,"Target":2,"x":0,"y":-150,"Labels":["b"]}]}]})";

} // namespace

class TestAutomatonEditor : public QObject {
    Q_OBJECT
private slots:
    void initTestCase()
    {
        QVERIFY(m_directory.isValid());
        Storage::instance().setFile(m_directory.filePath(QStringLiteral("storage.json")));
        QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
        gui::applyTheme();
        I18n::instance().setLanguage(QStringLiteral("EN"));
    }

    void createsStatesAndTransitionsWithTheMouse()
    {
        open("DEA", "{}");
        QCOMPARE(automaton().states.size(), 1);
        QVERIFY(automaton().states[0].start);

        click(button("addState"));
        QCOMPARE(automaton().states.size(), 2);
        // move the new state to a free place
        const State added = automaton().states[1];
        drag(QPointF(added.x, added.y), QPointF(added.x + 203, added.y + 98));
        const State moved = automaton().states[1];
        QCOMPARE(std::fmod(moved.x, 10), 0.0);
        QVERIFY(std::abs(moved.x - added.x - 200) <= 10 && std::abs(moved.y - added.y - 100) <= 10);

        click(button("addTransition"));
        QVERIFY(canvas()->transitionMode());
        clickAt(QPointF(automaton().states[0].x, automaton().states[0].y));
        clickAt(QPointF(moved.x, moved.y));
        QVERIFY(!canvas()->transitionMode());
        QCOMPARE(automaton().states[0].transitions.size(), 1);
        QCOMPARE(automaton().states[0].transitions[0].target, moved.id);
        QCOMPARE(automaton().states[0].transitions[0].labels, QList<Label>{Label::plain(QStringLiteral("a"))});

        // undo and redo everything
        const QString complete = document()->toJson();
        int steps = 0;
        while (document()->canUndo()) {
            QTest::keyClick(m_editor.get(), Qt::Key_Z, Qt::ControlModifier);
            QVERIFY(++steps < 10);
        }
        QCOMPARE(steps, 3);
        QCOMPARE(automaton().states.size(), 1);
        QVERIFY(!button("undo")->isEnabled());
        while (document()->canRedo())
            click(button("redo"));
        QCOMPARE(document()->toJson(), complete);
    }

    void editsStatesInThePopup()
    {
        open("DEA", OddA);
        clickAt(QPointF(300, 200));
        auto *popup = m_editor->findChild<StatePopup *>();
        QVERIFY(popup && popup->isVisible());
        QVERIFY(m_editor->rect().contains(popup->geometry()));
        auto *name = popup->findChild<QLineEdit *>(QStringLiteral("stateName"));
        name->selectAll();
        QTest::keyClicks(name, QStringLiteral("odd"));
        clickAt(QPointF(300, 500)); // closing takes over the text at once
        QCOMPARE(automaton().states[1].name, QStringLiteral("odd"));
        QTRY_VERIFY(!m_editor->findChild<StatePopup *>());
        QTest::qWait(50);
        QCOMPARE(automaton().states.size(), 2);
    }

    void editsLabelsInThePopup()
    {
        open("DEA", OddA);
        const TransitionGeometry geometry = document()->geometry()[0][0];
        const State from = automaton().states[0], to = automaton().states[1];
        clickAt(pointOnBezier({from.x, from.y}, {to.x, to.y}, geometry.control[0], geometry.control[1], 0.5));
        auto *popup = m_editor->findChild<TransitionPopup *>();
        QVERIFY(popup);
        click(popup->findChild<QAbstractButton *>(QStringLiteral("symbol_b")));
        QCOMPARE(automaton().states[0].transitions[0].labels.size(), 2);
        QVERIFY(!document()->check().correct); // b is used twice now
        QTest::qWait(20);
        click(popup->findChild<QAbstractButton *>(QStringLiteral("deleteTransition")));
        QCOMPARE(automaton().states[0].transitions.size(), 1);
        QTRY_VERIFY(!m_editor->findChild<TransitionPopup *>());
    }

    void simulatesTypedInput()
    {
        open("DEA", OddA);
        click(button("simulation"));
        click(button("openKeyboard"));
        QTest::keyClicks(m_editor.get(), QStringLiteral("abA!"));
        const QStringList input{QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("a")};
        QCOMPARE(automaton().simulationInput, input);
        click(button("key_a"));
        QCOMPARE(automaton().simulationInput.size(), 4);

        m_editor->player()->setSpeed(SimulationPlayer::MaxSpeed);
        click(button("startSimulation"));
        QVERIFY(m_editor->player()->isRunning());
        QTRY_VERIFY(!m_editor->player()->isRunning());
        QCOMPARE(m_editor->player()->step(), 4);
        QVERIFY(m_editor->player()->result().accepted());
        QCOMPARE(automaton().lastInputs.size(), 1);
        QCOMPARE(automaton().acceptCache.value(acceptKey(automaton().simulationInput)), 1);

        // the results become invalid when the automaton changes
        document()->setFinal(2, false);
        document()->setFinal(1, true);
        QVERIFY(automaton().acceptCache.isEmpty());
        QVERIFY(!m_editor->player()->configuration());
        click(button("checkAllInputs"));
        QTRY_COMPARE(automaton().acceptCache.value(acceptKey(automaton().lastInputs[0])), -1);

        // random words belong to the language
        for (int i = 0; i < 5; ++i) {
            click(button("randomInput"));
            QVERIFY(simulate(automaton(), document()->type(), automaton().simulationInput).accepted());
        }
    }

    void refusesToSimulateIncorrectAutomata()
    {
        open("DEA", OddA);
        document()->removeTransition({1, 0});
        DialogCloser closer;
        m_editor->startSimulation();
        QVERIFY(closer.count >= 1);
        QVERIFY(!m_editor->player()->isRunning());
        QCOMPARE(automaton().states[0].transitions.size(), 1); // completing was not confirmed
    }

    void savesAndReloads()
    {
        const QString id = open("DEA", OddA);
        const QString original = document()->toJson();
        document()->renameState(1, QStringLiteral("even"));
        Item stored;
        QVERIFY(ItemStore::automata().find(id, stored));
        QCOMPARE(stored.json, QString::fromUtf8(OddA)); // saving is delayed
        m_editor->save();
        QVERIFY(ItemStore::automata().find(id, stored));
        QCOMPARE(stored.json, document()->toJson());
        QVERIFY(stored.json != original);
        const QString json = document()->toJson();
        m_editor = std::make_unique<AutomatonEditor>(stored, ItemStore::automata());
        QCOMPARE(document()->toJson(), json);
        QCOMPARE(automaton().states[0].name, QStringLiteral("even"));
    }

    void savesAutomatically()
    {
        const QString id = open("NEA", OddA);
        document()->setFinal(1, true);
        Item stored;
        const auto isSaved = [&] {
            return ItemStore::automata().find(id, stored) && stored.json == document()->toJson();
        };
        QVERIFY(!isSaved());
        QTRY_VERIFY_WITH_TIMEOUT(isSaved(), 5000);
    }

    void editsTheTransitionTable()
    {
        open("NEA", OddA);
        DeltaTable table(document());
        QVERIFY(table.toHtml().contains(QStringLiteral("{q1}")));
        QVERIFY(table.toHtml().contains(QStringLiteral("∅")));
        click(table.findChild<QAbstractButton *>(QStringLiteral("addState")));
        QTRY_COMPARE(table.newStates().size(), 1);
        const int added = table.newStates().first();
        document()->toggleTarget(1, QStringLiteral("a"), added);
        QCOMPARE(document()->targets(1, QStringLiteral("a")), (QList<int>{2, added}));
        document()->toggleTarget(1, QStringLiteral("a"), added);
        QCOMPARE(document()->targets(1, QStringLiteral("a")), QList<int>{2});
    }

    void transformationsKeepTheLanguage()
    {
        open("DEA", OddA);
        const Automaton original = automaton();
        QSignalSpy opened(&gui::Navigator::instance(), &gui::Navigator::requested);

        m_editor->minimise();
        compareLanguages(original, AutomatonType::DEA, automaton(), AutomatonType::DEA);
        QVERIFY(document()->canUndo());

        m_editor->convertToNEA();
        QCOMPARE(opened.size(), 1);
        const Item nea = openedItem(opened, ItemStore::automata());
        QCOMPARE(nea.text("Type"), QStringLiteral("NEA"));
        QCOMPARE(nea.name, m_editor->item().name);
        compareLanguages(original, AutomatonType::DEA, Automaton::fromJsonString(nea.json), AutomatonType::NEA);

        m_editor = std::make_unique<AutomatonEditor>(nea, ItemStore::automata());
        m_editor->convertToDEA();
        const Item dea = openedItem(opened, ItemStore::automata());
        QCOMPARE(dea.text("Type"), QStringLiteral("DEA"));
        compareLanguages(original, AutomatonType::DEA, Automaton::fromJsonString(dea.json), AutomatonType::DEA);

        m_editor->convertToGrammar();
        QCOMPARE(opened.last().at(0).value<gui::ModuleId>(), gui::ModuleId::Grammars);
        const Item grammar = openedItem(opened, ItemStore::grammars());
        QVERIFY(grammar.text("GrammarText").contains(QStringLiteral("->")));
        const QJsonObject content = QJsonDocument::fromJson(grammar.json.toUtf8()).object();
        QCOMPARE(content["inputText"].toString(), grammar.text("GrammarText"));
        QVERIFY(content.contains("bnf") && content["lex"].toObject().contains("rules"));
    }

    void combinesTwoAutomata()
    {
        open("DEA", OddA);
        const Automaton original = automaton();
        Automaton endsWithB = original;
        endsWithB.states[0].transitions = {{1, 1, 0, -150, {Label::plain(QStringLiteral("a"))}},
                                           {1, 2, 0, 0, {Label::plain(QStringLiteral("b"))}}};
        endsWithB.states[1].transitions = {{2, 1, 0, 0, {Label::plain(QStringLiteral("a"))}},
                                           {2, 2, 0, -150, {Label::plain(QStringLiteral("b"))}}};
        QVERIFY(checkAutomaton(endsWithB, AutomatonType::DEA).correct);
        m_editor->combineWith(endsWithB);
        QVERIFY(document()->check().correct);
        for (const QStringList &word : shortWords()) {
            const bool both = simulate(original, AutomatonType::DEA, word).accepted()
                && simulate(endsWithB, AutomatonType::DEA, word).accepted();
            QCOMPARE(simulate(automaton(), document()->type(), word).accepted(), both);
        }
    }

    /// Presses every entry of the menus "Transform" and "Convert" for every type.
    void everyMenuEntry_data() { allTypesCanBeShown_data(); }
    void everyMenuEntry()
    {
        QFETCH(QString, type);
        const QByteArray json = sample(type);
        const QStringList transformations{QStringLiteral("NEAWITHOUTEPSILON"), QStringLiteral("OPTIMIZENEA"),
                                          QStringLiteral("MINIMALDEA"), QStringLiteral("7TO6TUPLENKA"),
                                          QStringLiteral("COMBINETWOEA")};
        const QStringList conversions{QStringLiteral("NEATODEA"), QStringLiteral("DEATONEA"),
                                      QStringLiteral("TOGRAMMAR"), QStringLiteral("EATOREGEXP"),
                                      QStringLiteral("DOWNLOADGRAPHSVG"), QStringLiteral("DOWNLOADGRAPHPNG"),
                                      QStringLiteral("TRANSFORMTOLATEX")};
        int pressed = 0;
        for (const QString &entry : transformations + conversions) {
            for (const Item &item : ItemStore::automata().items())
                ItemStore::automata().remove(item.id);
            open(type.toLatin1().constData(), json); // an equal automaton to combine with
            open(type.toLatin1().constData(), json);
            QVERIFY2(document()->check().correct, qPrintable(document()->check().message.text()));
            const Automaton original = automaton();
            const AutomatonType originalType = document()->type();
            DialogAnswerer answers(m_directory.filePath(type + entry));
            QSignalSpy opened(&gui::Navigator::instance(), &gui::Navigator::requested);
            if (!pressMenuEntry(entry))
                continue;
            ++pressed;
            const QString context = type + QLatin1Char(' ') + entry + QStringLiteral(": ") + answers.texts.join(u'|');
            QVERIFY2(!answers.texts.join(u'|').contains(T("ERROR")), qPrintable(context));
            if (transformations.contains(entry)) {
                QVERIFY2(document()->check().correct, qPrintable(context));
                // an automaton combined with an equal one accepts the same words as well
                compareLanguages(original, originalType, automaton(), originalType);
            } else if (entry == QLatin1String("TOGRAMMAR")) {
                QCOMPARE(opened.size(), 1);
                const QString text = openedItem(opened, ItemStore::grammars()).text("GrammarText");
                // the pushdown automaton accepts a^n b^n
                const QStringList word = isPushdown(originalType) ? QStringList{"a", "a", "b", "b"} : QStringList{"a"};
                const bool pushdown = isPushdown(originalType);
                const Automaton parser = pushdown ? contextFreeGrammarToNKA(text) : regularGrammarToNEA(text);
                for (const QStringList &candidate : shortWords())
                    if (candidate.size() <= 4)
                        QCOMPARE(accepts(parser, pushdown ? AutomatonType::NKA : AutomatonType::NEA, candidate),
                                 accepts(original, originalType, candidate));
                QVERIFY(accepts(original, originalType, word));
            } else if (entry == QLatin1String("EATOREGEXP")) {
                QCOMPARE(opened.size(), 1); // the dialog was accepted
                compareLanguages(original, originalType, regexToNEA(opened[0][1].toString()), AutomatonType::NEA);
            } else if (entry.startsWith(QLatin1String("DOWNLOAD"))) {
                QFile file(m_directory.filePath(type + entry));
                QVERIFY2(file.open(QIODevice::ReadOnly) && file.size() > 100, qPrintable(context));
                if (entry.endsWith(QLatin1String("PNG")))
                    QVERIFY(!QImage::fromData(file.readAll()).isNull());
                else
                    QVERIFY(QSvgRenderer(file.readAll()).isValid());
            } else if (entry == QLatin1String("TRANSFORMTOLATEX")) {
                QVERIFY2(answers.texts.join(u'|').contains(QStringLiteral("\\begin")), qPrintable(context));
            }
        }
        QVERIFY(pressed >= (isFinite(typeFromName(type)) ? 5 : 2));
    }

    /// The question marks next to the entries.
    void helpTexts()
    {
        open("NEA", OddA);
        DialogAnswerer answers{QString()};
        int count = 0;
        for (QMenu *menu : m_editor->findChildren<QMenu *>())
            for (QToolButton *hint : menu->findChildren<QToolButton *>()) {
                hint->click();
                QTest::qWait(60);
                ++count;
            }
        QVERIFY(count >= 5);
        QVERIFY(answers.texts.join(u'|').contains(T("AUTOEDIT.TRANSFORM.NEATODEAHINT")));
        QVERIFY(!answers.texts.join(u'|').contains(QStringLiteral("AUTOEDIT.")));
    }

    void backgroundWorkReportsErrors()
    {
        int result = 0;
        runInBackground(nullptr, [&] { result = 42; });
        QCOMPARE(result, 42);
        QVERIFY_THROWS_EXCEPTION(Error, runInBackground(nullptr, [] { throw Error(QStringLiteral("failed")); }));
        runInBackground(nullptr, [&] { // long enough for the wait dialog
            QThread::msleep(500);
            result = 43;
        });
        QCOMPARE(result, 43);
    }

    void allTypesCanBeShown_data()
    {
        QTest::addColumn<QString>("type");
        for (const char *type : {"DEA", "NEA", "MEALY", "MOORE", "DKA", "NKA", "TM"})
            QTest::newRow(type) << QString::fromLatin1(type);
    }
    void darkTheme()
    {
        for (const char *type : {"DEA", "NKA", "TM"}) {
            gui::setThemeMode(gui::ThemeMode::Light);
            open(type, sample(QString::fromLatin1(type)).constData());
            const QImage image = renderImage(automaton(), document()->type(), 1);
            const QByteArray svg = renderSvg(automaton(), document()->type(), QString());

            gui::setThemeMode(gui::ThemeMode::Dark); // with an open editor
            const QImage dark = canvas()->grab().toImage();
            QCOMPARE(dark.pixelColor(1, 1), gui::color::Background.dark());
            // exported pictures are for documents and stay light
            QCOMPARE(renderImage(automaton(), document()->type(), 1), image);
            QCOMPARE(renderSvg(automaton(), document()->type(), QString()), svg);

            document()->setInput({QStringLiteral("a"), QStringLiteral("b")});
            m_editor->setSimulationVisible(true);
            m_editor->startSimulation();
            clickAt(document()->geometry()[0][0].text);
            QVERIFY(m_editor->findChild<TransitionPopup *>());
            grab(*m_editor, QStringLiteral("dark_%1.png").arg(QLatin1String(type)));
        }
        open("NEA", OddA);
        DeltaTable table(document());
        grab(table, QStringLiteral("dark_table.png"));
        gui::setThemeMode(gui::ThemeMode::Light);
    }

    void allTypesCanBeShown()
    {
        QFETCH(QString, type);
        open(type.toLatin1().constData(), "{}");
        const TransitionRef loop = document()->addTransition(1, 1);
        clickAt(document()->geometry()[0][0].text);
        QVERIFY(m_editor->findChild<TransitionPopup *>());
        QCOMPARE(canvas()->selectedTransition(), loop);
        document()->setAllowPartial(true);
        document()->setFinal(1, true);
        QVERIFY(document()->check().correct);
        document()->setInput({automaton().alphabet[0]});
        m_editor->startSimulation();
        QVERIFY(m_editor->player()->configuration());
        QVERIFY(!m_editor->grab().isNull());
        QVERIFY(!renderImage(automaton(), document()->type(), 1).isNull());
        QVERIFY(QSvgRenderer(renderSvg(automaton(), document()->type(), type)).isValid());

        I18n::instance().setLanguage(QStringLiteral("DE")); // rebuilds the user interface
        m_editor->retranslate();
        I18n::instance().setLanguage(QStringLiteral("EN"));
        QVERIFY(m_editor->player()->configuration());
        QVERIFY(!m_editor->grab().isNull());
    }

    void importsFiles()
    {
        const std::unique_ptr<gui::Module> module(gui::createAutomataModule(nullptr));
        const auto import = [&](const char *name, const QByteArray &content) {
            QFile file(m_directory.filePath(QString::fromLatin1(name)));
            return file.open(QIODevice::WriteOnly) && file.write(content) == content.size() && file.flush()
                && module->importFile(file.fileName());
        };
        const auto count = [] { return ItemStore::automata().items().size(); };
        const auto stored = [](const char *name) {
            for (const Item &item : ItemStore::automata().items())
                if (item.name == QLatin1String(name))
                    return item;
            return Item();
        };
        QVERIFY(import("a.json", QByteArray(R"({"name":"Imported","type":"NEA","automaton":)") + OddA + "}"));
        QCOMPARE(stored("Imported").text("Type"), QStringLiteral("NEA"));

        QVERIFY(import("Old file.xml", R"(<?xml version="1.0"?><AUTOMATON><TYPE value="DEA"/>
            <ALPHABET><ITEM value="a"/></ALPHABET>
            <STATE name="p" finalstate="false"><TRANSITION target="q"><LABEL read="a"/></TRANSITION></STATE>
            <STATE name="q" finalstate="true"/><INITIALSTATE value="p"/></AUTOMATON>)"));
        const Automaton old = Automaton::fromJsonString(stored("Old file").json);
        QCOMPARE(old.states.size(), 2);
        QVERIFY(old.states[0].x != old.states[1].x || old.states[0].y != old.states[1].y); // was laid out

        const auto before = count();
        DialogCloser closer;
        QVERIFY(!import("b.json", "[]"));
        QVERIFY(!import("c.json", "{\"type\":\"DEA\"}"));
        QVERIFY(!import("d.json", "{\"type\":\"XYZ\",\"automaton\":{}}"));
        QVERIFY(!import("e.json", R"({"type":"DEA","automaton":{"States":[{"ID":1,"Transitions":[{"Target":7,"Labels":[]}]}]}})"));
        QCOMPARE(closer.count, 4);
        QCOMPARE(count(), before);
    }

private:
    static QByteArray sample(const QString &type)
    {
        Automaton a = Automaton::fromJson(QJsonDocument::fromJson(OddA).object());
        a.allowPartial = true;
        const auto setLabels = [&a](auto label) {
            for (State &state : a.states)
                for (Transition &transition : state.transitions)
                    for (Label &old : transition.labels)
                        old = label(old.read);
        };
        if (type == QLatin1String("NEA")) {
            State last = a.states[1]; // reached with epsilon, accepts one more b*a
            last.id = 3;
            last.name = QStringLiteral("q2");
            last.y += 200;
            last.transitions = {{3, 3, 0, 150, {Label::plain(QString())}}};
            a.states[1].final = false;
            a.states[1].transitions.append({2, 3, 0, 0, {Label::plain(QString()), Label::plain(QStringLiteral("b"))}});
            a.states.append(last);
        } else if (type == QLatin1String("MEALY")) {
            setLabels([](const QString &read) { return Label::mealy(read, read); });
        } else if (type == QLatin1String("MOORE")) {
            a.states[0].output = QStringLiteral("a");
            a.states[1].output = QStringLiteral("b");
        } else if (type == QLatin1String("TM")) {
            a.stackAlphabet = QStringList{"$", "a", "b"};
            setLabels([](const QString &read) { return Label::tape(read, read, QStringLiteral("R")); });
        } else if (type.endsWith(QLatin1String("KA"))) { // a^n b^n, n > 0
            a.stackAlphabet = QStringList{"$", "a"};
            const QString x = QStringLiteral("a"), y = QStringLiteral("b"), bottom = QStringLiteral("$");
            State last = a.states[1];
            last.id = 3;
            last.name = QStringLiteral("q2");
            last.x += 200;
            last.transitions.clear();
            a.states[1].final = false;
            a.states[0].transitions = {{1, 1, 0, -150, {Label::stack(bottom, x, {x, bottom}), Label::stack(x, x, {x, x})}},
                                       {1, 2, 0, 0, {Label::stack(x, y, {})}}};
            a.states[1].transitions = {{2, 2, 0, -150, {Label::stack(x, y, {})}},
                                       {2, 3, 0, 0, {Label::stack(bottom, QString(), {bottom})}}};
            a.states.append(last);
        }
        return a.toJsonString().toUtf8();
    }
    static void grab(QWidget &widget, const QString &name)
    {
        const QString directory = qEnvironmentVariable("FLACI_SCREENSHOTS");
        if (!directory.isEmpty())
            widget.grab().save(directory + QLatin1Char('/') + name);
    }
    bool pressMenuEntry(const QString &key)
    {
        const QString text = buttonText(T(QStringLiteral("AUTOEDIT.TRANSFORM.") + key));
        for (QMenu *menu : m_editor->findChildren<QMenu *>())
            for (QPushButton *button : menu->findChildren<QPushButton *>())
                if (button->text() == text) {
                    button->click(); // the action runs in the next round of the event loop
                    QTest::qWait(150);
                    return true;
                }
        return false;
    }
    QString open(const char *type, const char *json)
    {
        Item item;
        item.name = QStringLiteral("Test");
        item.json = QString::fromUtf8(json);
        item.setText("Type", QString::fromLatin1(type));
        item = ItemStore::automata().add(item);
        m_editor = std::make_unique<AutomatonEditor>(item, ItemStore::automata());
        m_editor->resize(1300, 800);
        m_editor->show();
        m_editor->activateWindow(); // shortcuts need the active window
        [&] { QVERIFY(QTest::qWaitForWindowActive(m_editor.get())); }();
        return item.id;
    }
    AutomatonDocument *document() { return m_editor->document(); }
    const Automaton &automaton() { return document()->automaton(); }
    Canvas *canvas() { return m_editor->findChild<Canvas *>(); }
    QAbstractButton *button(const char *name)
    {
        QCoreApplication::processEvents(); // shows rebuilt lists and removes the previous ones
        for (QAbstractButton *button : m_editor->findChildren<QAbstractButton *>(QString::fromLatin1(name)))
            if (button->isVisible())
                return button;
        return nullptr;
    }
    static void click(QAbstractButton *button)
    {
        QVERIFY(button);
        QVERIFY(button->isVisibleTo(button->window()) && button->isEnabled());
        QTest::mouseClick(button, Qt::LeftButton);
    }
    void clickAt(const QPointF &point)
    {
        QTest::mouseMove(canvas(), canvas()->toWidget(point));
        QTest::mouseClick(canvas(), Qt::LeftButton, {}, canvas()->toWidget(point));
    }
    void drag(const QPointF &from, const QPointF &to)
    {
        // the canvas may grow while dragging, all positions refer to the start
        const QPoint start = canvas()->toWidget(from), end = canvas()->toWidget(to);
        QTest::mousePress(canvas(), Qt::LeftButton, {}, start);
        for (int i = 1; i <= 5; ++i) {
            const QPoint position = start + (end - start) * i / 5;
            QMouseEvent move(QEvent::MouseMove, position, canvas()->mapToGlobal(position), Qt::NoButton,
                             Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(canvas(), &move);
        }
        QTest::mouseRelease(canvas(), Qt::LeftButton, {}, end);
    }
    static Item openedItem(const QSignalSpy &spy, const ItemStore &store)
    {
        Item item;
        [&] { QVERIFY(store.find(spy.last().at(1).toString(), item)); }();
        return item;
    }
    /// All words over {a, b} with up to six symbols.
    static QList<QStringList> shortWords()
    {
        QList<QStringList> words;
        for (int number = 1; number < 128; ++number) {
            QStringList word;
            for (int rest = number; rest > 1; rest /= 2)
                word.append(rest % 2 ? QStringLiteral("a") : QStringLiteral("b"));
            words.append(word);
        }
        return words;
    }
    /// Finite automata are checked with sets of states, because the simulation limits the number of machines.
    static bool accepts(const Automaton &a, AutomatonType type, const QStringList &word)
    {
        if (!isFinite(type))
            return simulate(a, type, word).accepted();
        const auto follow = [&a](const QSet<int> &from, const QString &symbol) {
            QSet<int> targets;
            for (const State &state : a.states)
                for (const Transition &transition : state.transitions)
                    if (from.contains(state.id) && transition.hasPlain(symbol))
                        targets.insert(transition.target);
            return targets;
        };
        const auto close = [&follow](QSet<int> states) {
            for (qsizetype size = -1; size != states.size();) {
                size = states.size();
                states |= follow(states, QString());
            }
            return states;
        };
        QSet<int> states = close({a.startState()->id});
        for (const QString &symbol : word)
            states = close(follow(states, symbol));
        return std::any_of(a.states.cbegin(), a.states.cend(),
                           [&states](const State &state) { return state.final && states.contains(state.id); });
    }
    static void compareLanguages(const Automaton &a, AutomatonType typeA, const Automaton &b, AutomatonType typeB)
    {
        for (const QStringList &word : shortWords())
            QCOMPARE(accepts(b, typeB, word), accepts(a, typeA, word));
    }

    QTemporaryDir m_directory;
    std::unique_ptr<AutomatonEditor> m_editor;
};

QTEST_MAIN(TestAutomatonEditor)
#include "test_automatoneditor.moc"
