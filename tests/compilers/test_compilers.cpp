// Drives the T-diagram module like a user.
#include "../app/fakeserver.h"
#include "core/i18n.h"
#include "core/js.h"
#include "gui/theme.h"
#include "modules/compilers/componentpalette.h"
#include "modules/compilers/diagramcanvas.h"
#include "modules/compilers/diagrameditor.h"
#include "modules/compilers/diagramio.h"
#include "modules/compilers/htmlview.h"
#include "modules/vcc/compilereditor.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialog>
#include <QDir>
#include <QJsonDocument>
#include <QLineEdit>
#include <QLoggingCategory>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTextBrowser>
#include <QToolButton>

using namespace flaci;
using namespace flaci::gui;
using namespace flaci::tdiag;

namespace {

/// Definition translating words of "a" to a JavaScript program printing their length and its input.
const char *Definition =
    "{\"lex\":{\"rules\":[{\"name\":\"a\",\"expression\":\"a\"}]},\"bnf\":["
    "{\"name\":\"S\",\"rhs\":[[[{\"name\":\"L\",\"type\":\"nt\"}],\"$$ = 'return ' + $1 + ' + input;';\"]]},"
    "{\"name\":\"L\",\"rhs\":[[[{\"name\":\"L\",\"type\":\"nt\"},{\"name\":\"a\",\"type\":\"t\"}],\"$$ = $1 + 1;\"],"
    "[[{\"name\":\"a\",\"type\":\"t\"}],\"$$ = 1;\"]]}]}";

Element element(ElementType type, double x, double y, const QString &written = {}, const QString &code = {})
{
    Element e;
    e.type = type;
    e.x = x;
    e.y = y;
    e.name = "N";
    e.written = written;
    e.code = code;
    e.source = "";
    return e;
}

bool fails(const std::function<void()> &action)
{
    try {
        action();
    } catch (const flaci::Error &) {
        return true;
    }
    return false;
}

} // namespace

class CompilersTest : public QObject {
    Q_OBJECT

private:
    QTemporaryDir m_directory;
    QUrl m_opened;
    CompilerLibrary m_library;

    Compiler createCompiler()
    {
        Compiler compiler;
        compiler.name = "Length";
        compiler.type = "compiler";
        compiler.inputLanguage = "A";
        compiler.outputLanguage = "JS";
        compiler.json = QString::fromUtf8(Definition);
        return m_library.create(compiler);
    }

    /// Definition -> TDL compiler -> executable compiler with program, output program and I/O blocks.
    QString chain(const Compiler &compiler)
    {
        Diagram diagram(m_library);
        diagram.load("[]");
        Element definition = element(ElementType::Compiler, 50, 100, "TDL");
        definition.input = "A";
        definition.output = "JS";
        definition.name = compiler.name;
        definition.source = compiler.id;
        diagram.add(definition);
        Element vcc = element(ElementType::Compiler, 150, 150, "JS");
        vcc.input = "TDL";
        vcc.output = "JS";
        vcc.source = "vcc";
        vcc.preset = true;
        diagram.add(vcc);
        Element result = element(ElementType::Compiler, 250, 100, "JS");
        result.input = "A";
        result.output = "JS";
        diagram.add(result);
        diagram.add(element(ElementType::Program, 200, 50, "A", "aaa"));
        diagram.add(element(ElementType::Program, 400, 50, "JS"));
        diagram.add(element(ElementType::Io, 350, 50, {}, "!"));
        diagram.add(element(ElementType::Io, 450, 50));
        return diagram.toJson();
    }

    static std::unique_ptr<DiagramEditor> openEditor(const Item &item)
    {
        auto editor = std::make_unique<DiagramEditor>(item, ItemStore::diagrams());
        editor->resize(1200, 700);
        editor->show();
        editor->activated();
        QCoreApplication::processEvents();
        return editor;
    }
    static Item createItem(const QString &json)
    {
        Item item;
        item.name = "Test";
        item.json = json;
        return ItemStore::diagrams().add(item);
    }
    static void click(QWidget *parent, const char *name)
    {
        auto *button = parent->findChild<QAbstractButton *>(QString::fromLatin1(name));
        QVERIFY2(button, name);
        QVERIFY2(button->isEnabled(), name);
        button->click();
    }
    static bool enabled(QWidget *parent, const char *name)
    {
        return parent->findChild<QAbstractButton *>(QString::fromLatin1(name))->isEnabled();
    }
    static void clickCanvas(DiagramEditor &editor, const QPoint &position)
    {
        QTest::mouseClick(editor.findChild<DiagramCanvas *>(), Qt::LeftButton, {}, position);
    }
    static void dragCanvas(DiagramEditor &editor, const QPoint &from, const QPoint &to)
    {
        auto *canvas = editor.findChild<DiagramCanvas *>();
        QTest::mousePress(canvas, Qt::LeftButton, {}, from);
        moveMouse(canvas, (from + to) / 2);
        moveMouse(canvas, to);
        QTest::mouseRelease(canvas, Qt::LeftButton, {}, to);
    }
    static void moveMouse(QWidget *widget, const QPoint &position)
    {
        QMouseEvent event(QEvent::MouseMove, position, widget->mapToGlobal(position), Qt::NoButton, Qt::LeftButton, {});
        QApplication::sendEvent(widget, &event);
    }
    /// Drags a component so that its top left corner lands at `target` of the canvas.
    static void dragComponent(DiagramEditor &editor, ElementType type, const QPoint &target)
    {
        auto *palette = editor.findChild<ComponentPalette *>();
        const QRect rect = ComponentPalette::componentRect(type);
        QTest::mousePress(palette, Qt::LeftButton, {}, rect.topLeft() + QPoint(10, 10));
        const QPoint global = editor.findChild<DiagramCanvas *>()->mapToGlobal(target);
        const QPoint end = palette->mapFromGlobal(global) + QPoint(rect.width() / 2, rect.height() / 2);
        moveMouse(palette, end - QPoint(30, 30));
        moveMouse(palette, end);
        QTest::mouseRelease(palette, Qt::LeftButton, {}, end);
    }
    /// Handles the next dialog; `action` has to close it.
    static void onDialog(const std::function<void(QDialog *)> &action)
    {
        QTimer::singleShot(50, qApp, [action] {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!dialog)
                qFatal("no dialog");
            action(dialog);
        });
    }
    static void enterCode(const QString &code)
    {
        onDialog([code](QDialog *dialog) {
            dialog->findChild<QPlainTextEdit *>("code")->setPlainText(code);
            dialog->findChild<QPlainTextEdit *>("code")->document()->setModified(true);
            dialog->findChild<QPushButton *>("ok")->click();
        });
    }
    static void chooseSource(const QString &name)
    {
        onDialog([name](QDialog *dialog) {
            auto *button = dialog->findChild<QRadioButton *>(name);
            if (!button)
                qFatal("no choice %s", qPrintable(name));
            button->setChecked(true);
            dialog->findChild<QPushButton *>("ok")->click();
        });
    }
    static void runDiagram(DiagramEditor &editor)
    {
        editor.runner().setStepDelay(1);
        QSignalSpy finished(&editor.runner(), &DiagramRunner::finished);
        click(&editor, "run");
        QVERIFY(!finished.isEmpty() || finished.wait(30000));
    }

public slots:
    void openedUrl(const QUrl &url) { m_opened = url; }

private slots:
    void initTestCase()
    {
        QLoggingCategory::setFilterRules("qt.qml.usedbeforedeclared=false");
        Storage::instance().setFile(m_directory.filePath("storage.json"));
        I18n::instance().setLanguage("DE");
        applyTheme();
    }

    void presets()
    {
        QStringList ids;
        for (const Compiler &preset : CompilerLibrary::presets()) {
            ids.append(preset.id);
            QVERIFY(!QJsonDocument::fromJson(preset.json.toUtf8()).object()["bnf"].toArray().isEmpty());
        }
        QCOMPARE(ids, QStringList({"vcc", "ps2png", "png", "pdf", "schemejs"}));
    }

    /// Program, compiler, output program and interpreter created with mouse and dialogs.
    void createWithMouse()
    {
        const Item item = createItem("[]");
        const Compiler compiler = createCompiler();
        auto editor = openEditor(item);
        Diagram &diagram = editor->diagram();

        chooseSource("source_schemejs");
        dragComponent(*editor, ElementType::Interpreter, {200, 250});
        QCOMPARE(diagram.elements().size(), 1);
        QCOMPARE(diagram.find(1)->name, "Scheme Interpreter");
        QCOMPARE(diagram.find(1)->x, 200.0);
        QCOMPARE(diagram.find(1)->y, 250.0);

        enterCode("(* 6 (string->number input))");
        dragComponent(*editor, ElementType::Program, {200, 150});
        QCOMPARE(diagram.find(2)->written, "SCM"); // adopted from the interpreter
        QCOMPARE(diagram.find(2)->dockedBottom, 1);
        QCOMPARE(diagram.find(1)->dockedTop, 2);

        enterCode("7");
        dragComponent(*editor, ElementType::Io, {150, 150});
        QCOMPARE(diagram.find(3)->name, "E");
        QCOMPARE(diagram.find(3)->dockedRight, 2);
        dragComponent(*editor, ElementType::Io, {250, 150}); // receives the output, no dialog
        QCOMPARE(diagram.find(4)->name, "A");
        QCOMPARE(diagram.find(4)->dockedLeft, 2);
        dragComponent(*editor, ElementType::Comment, {400, 20});
        QCOMPARE(diagram.find(5)->name, "Kommentar");

        // dropping outside creates nothing
        dragComponent(*editor, ElementType::Program, {-300, 100});
        QCOMPARE(diagram.elements().size(), 5);

        clickCanvas(*editor, {210, 160});
        QCOMPARE(diagram.selection(), QList<int>({2}));
        clickCanvas(*editor, {210, 160});
        QCOMPARE(diagram.selection().size(), 4); // everything connected
        runDiagram(*editor);
        QCOMPARE(diagram.find(4)->code, "42");
        QVERIFY(editor->findChild<QPlainTextEdit *>("logText")->toPlainText().contains("Ausgabe:\n42"));

        // the group moves together, also at the edge
        dragCanvas(*editor, {210, 160}, {-400, 260});
        QCOMPARE(diagram.find(3)->x, 0.0);
        QCOMPARE(diagram.find(2)->x, 50.0);
        QCOMPARE(diagram.find(2)->y, 250.0);
        QCOMPARE(diagram.find(2)->dockedBottom, 1);
        click(editor.get(), "undo");
        QCOMPARE(diagram.find(2)->x, 200.0);
        QVERIFY(diagram.selection().isEmpty());
        click(editor.get(), "redo");
        QCOMPARE(diagram.find(2)->x, 50.0);

        editor->save();
        Item stored;
        QVERIFY(ItemStore::diagrams().find(item.id, stored));
        auto reloaded = openEditor(stored);
        QCOMPARE(reloaded->diagram().toJson(), diagram.toJson());
        QCOMPARE(reloaded->diagram().find(4)->code, ""); // generated content is not saved
        QCOMPARE(reloaded->diagram().find(2)->code, "(* 6 (string->number input))");
        Q_UNUSED(compiler)
    }

    void compileAndRun()
    {
        auto editor = openEditor(createItem(chain(createCompiler())));
        Diagram &diagram = editor->diagram();
        QVERIFY(!diagram.find(3)->isCodeDefined());
        clickCanvas(*editor, {160, 160});
        clickCanvas(*editor, {160, 160});
        QCOMPARE(diagram.selection().size(), 7);
        runDiagram(*editor);
        QVERIFY(diagram.find(3)->code.contains("Jison generated parser"));
        QCOMPARE(diagram.find(5)->code, "return 3 + input;");
        QCOMPARE(diagram.find(7)->code, "3!");
        QVERIFY(diagram.find(3)->isCodeDefined());

        // with the LL(1) generator the left recursive grammar is rejected
        diagram.find(1)->generator = "LL1";
        runDiagram(*editor);
        QVERIFY(editor->runner().log().contains("Grammar is not LL1!"));
    }

    /// Programs loaded from the web, before running and with the button of the code dialog.
    void programFromUrl()
    {
        FakeServer server;
        server.pages["/program.js"] = "return 'v1 ' + input + ' ä';";
        Element program = element(ElementType::Program, 200, 50, "JS", "return 'old';");
        program.fromURL = server.address() + "/program.js";
        Diagram source(m_library);
        source.load("[]");
        source.add(program);
        source.add(element(ElementType::Io, 150, 50, {}, "x"));
        source.add(element(ElementType::Io, 250, 50));
        auto editor = openEditor(createItem(source.toJson()));
        Diagram &diagram = editor->diagram();
        const auto run = [&] {
            clickCanvas(*editor, {380, 380}); // selects nothing
            clickCanvas(*editor, {210, 60});
            QCOMPARE(diagram.selection(), QList<int>({1}));
            runDiagram(*editor);
        };
        run();
        QCOMPARE(diagram.find(1)->code, "return 'v1 ' + input + ' ä';");
        QCOMPARE(diagram.find(3)->code, "v1 x ä");
        // without a connection and for missing files the code loaded last is used
        server.isDown = true;
        run();
        QCOMPARE(diagram.find(3)->code, "v1 x ä");
        server.isDown = false;
        server.pages.clear();
        run();
        QCOMPARE(diagram.find(3)->code, "v1 x ä");

        server.pages["/program.js"] = "return 'v2';";
        diagram.clearSelection();
        diagram.select(1);
        editor->refresh();
        onDialog([](QDialog *dialog) {
            QPushButton *reload = nullptr;
            for (QPushButton *button : dialog->findChildren<QPushButton *>())
                if (button->text() == T("TDIAG.RELOADFROMURL"))
                    reload = button;
            QVERIFY(reload);
            reload->click();
            QTRY_COMPARE(dialog->findChild<QPlainTextEdit *>("code")->toPlainText(), "return 'v2';");
            dialog->findChild<QPushButton *>("ok")->click();
        });
        click(editor.get(), "edit");
        QCOMPARE(diagram.find(1)->code, "return 'v2';");
    }

    /// Embedded PDF documents become links which open a temporary file.
    void pdfOutput()
    {
        const QByteArray pdf = "%PDF-1.4 \xff\x00 +/=";
        HtmlView view;
        view.setContent("<b>x</b><iframe src=\"data:application/pdf;base64," + pdf.toBase64() + "\"></iframe>");
        QVERIFY(view.toHtml().contains("application/pdf"));
        const QUrl link(view.document()->find("PDF").charFormat().anchorHref());
        QVERIFY(link.isValid());
        QDesktopServices::setUrlHandler("file", this, "openedUrl");
        QDesktopServices::setUrlHandler("https", this, "openedUrl");
        emit view.anchorClicked(link);
        QVERIFY(m_opened.isLocalFile());
        QFile file(m_opened.toLocalFile());
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), pdf);
        file.close();
        QVERIFY(file.remove());
        emit view.anchorClicked(QUrl("https://example.com/"));
        QCOMPARE(m_opened, QUrl("https://example.com/"));
        emit view.anchorClicked(QUrl("file:///C:/Windows/notepad.exe")); // output must not start programs
        QCOMPARE(m_opened, QUrl("https://example.com/"));
        QDesktopServices::unsetUrlHandler("file");
        QDesktopServices::unsetUrlHandler("https");
    }

    void stepDelay()
    {
        auto editor = openEditor(createItem(chain(createCompiler())));
        QSignalSpy steps(&editor->runner(), &DiagramRunner::stepFinished);
        QSignalSpy finished(&editor->runner(), &DiagramRunner::finished);
        QElapsedTimer timer;
        timer.start();
        editor->runner().run({2, 3, 5});
        QCOMPARE(steps.size(), 1);
        QVERIFY(finished.wait(20000));
        QCOMPARE(steps.size(), 3);
        QVERIFY(timer.elapsed() >= 2 * 750);
    }

    void postScript()
    {
        Diagram diagram(m_library);
        diagram.load("[]");
        Element compiler = element(ElementType::Compiler, 50, 50, "JS");
        compiler.input = "PS";
        compiler.output = "PNG";
        compiler.source = "ps2png";
        compiler.preset = true;
        diagram.add(compiler);
        diagram.add(element(ElementType::Program, 0, 0, "PS", "newpath 50 50 moveto 100 100 lineto stroke"));
        Element interpreter = element(ElementType::Interpreter, 200, 100, "JS");
        interpreter.input = "PNG";
        interpreter.source = "png";
        interpreter.preset = true;
        diagram.add(interpreter);
        diagram.add(element(ElementType::Program, 200, 0, "PNG"));
        diagram.add(element(ElementType::Io, 250, 0));
        QCOMPARE(runElement(diagram, 1).status, StepResult::Done);
        const QString html = runElement(diagram, 3).log;
        QVERIFY2(diagram.find(4)->code.startsWith(QString::fromLatin1("\x89PNG")), qPrintable(html.left(300)));
        const QString image = diagram.find(5)->code;
        QVERIFY(image.startsWith("<img src=\"data:image/png;base64,"));
        const QByteArray data = QByteArray::fromBase64(image.mid(32, image.lastIndexOf('"') - 32).toLatin1());
        QCOMPARE(QImage::fromData(data).size(), QSize(300, 300));
    }

    void alerts()
    {
        Diagram diagram(m_library);
        diagram.load("[]");
        diagram.add(element(ElementType::Program, 0, 0, "JS", "alert('hi'); return 1;"));
        QCOMPARE(runElement(diagram, 1).alerts, QStringList({"hi"}));
    }

    void properties()
    {
        const Compiler compiler = createCompiler();
        const Item item = createItem(chain(compiler));
        auto editor = openEditor(item);
        clickCanvas(*editor, {60, 110});
        auto *name = editor->findChild<QLineEdit *>("elementName");
        QVERIFY(name->isVisible() && name->isEnabled());
        QCOMPARE(name->text(), "Length");
        name->setFocus();
        name->selectAll();
        QTest::keyClicks(name, "Renamed");
        QTRY_COMPARE_WITH_TIMEOUT(editor->diagram().find(1)->name, "Renamed", 2000);
        QCOMPARE(m_library.find(compiler.id)->name, "Renamed");

        auto *generator = editor->findChild<QComboBox *>("elementGenerator");
        QVERIFY(generator->isVisible());
        generator->setCurrentIndex(1);
        emit generator->activated(1);
        QCOMPARE(m_library.find(compiler.id)->generator, "LL1");

        // predefined compilers and those receiving their code cannot be changed
        clickCanvas(*editor, {210, 210});
        QCOMPARE(editor->diagram().selection(), QList<int>({2}));
        QVERIFY(!name->isEnabled());
        QVERIFY(!enabled(editor.get(), "edit"));
        QVERIFY(enabled(editor.get(), "select"));
        clickCanvas(*editor, {360, 110});
        QCOMPARE(editor->diagram().selection(), QList<int>({3}));
        QVERIFY(!name->isEnabled());
        QVERIFY(!enabled(editor.get(), "select"));

        // a pending change is not lost when another element is selected
        clickCanvas(*editor, {210, 60});
        QCOMPARE(editor->diagram().selection(), QList<int>({4}));
        name->selectAll();
        QTest::keyClicks(name, "P1");
        clickCanvas(*editor, {700, 500});
        QCOMPARE(editor->diagram().find(4)->name, "P1");
        QVERIFY(editor->diagram().selection().isEmpty());

        // changes are saved after two seconds
        Item stored;
        QTRY_VERIFY_WITH_TIMEOUT(ItemStore::diagrams().find(item.id, stored) && stored.json.contains("P1"), 4000);
    }

    void copyAndDelete()
    {
        const Compiler compiler = createCompiler();
        auto editor = openEditor(createItem(chain(compiler)));
        clickCanvas(*editor, {60, 110});
        click(editor.get(), "copy");
        const Element *copy = editor->diagram().find(8);
        QVERIFY(copy);
        QCOMPARE(copy->name, "Length Kopie");
        QVERIFY(copy->source != compiler.id);
        QCOMPARE(m_library.find(copy->source)->json, m_library.find(compiler.id)->json);
        QCOMPARE(copy->x, 75.0);
        QTest::keyClick(editor->findChild<DiagramCanvas *>(), Qt::Key_Delete);
        QVERIFY(!editor->diagram().find(8));
        QVERIFY(!enabled(editor.get(), "delete"));
        click(editor.get(), "undo");
        QVERIFY(editor->diagram().find(8));
        click(editor.get(), "undo");
        QVERIFY(!enabled(editor.get(), "undo"));
        QVERIFY(enabled(editor.get(), "redo"));
    }

    void historyLimit()
    {
        Diagram diagram(m_library);
        diagram.load("[]");
        const int id = diagram.add(element(ElementType::Program, 0, 0, "A"));
        for (int i = 0; i < 80; ++i) {
            diagram.find(id)->x = i;
            diagram.addUndoStep();
        }
        int steps = 0;
        for (; diagram.canUndo(); ++steps)
            diagram.undo();
        QCOMPARE(steps, 49);
        QCOMPARE(diagram.find(id)->x, 30.0);
    }

    void sourceFromGrammar()
    {
        Item grammar;
        grammar.name = "G";
        grammar.json = QString::fromUtf8(Definition);
        ItemStore::grammars().add(grammar);
        auto editor = openEditor(createItem("[]"));
        chooseSource("newSourceFromGrammar");
        dragComponent(*editor, ElementType::Compiler, {100, 100});
        const Element *e = editor->diagram().find(1);
        QCOMPARE(e->name, "Compiler G");
        QCOMPARE(e->written, "TDL");
        const auto created = m_library.find(e->source);
        QVERIFY(created);
        QVERIFY(!created->json.contains("input")); // actions are removed
        QVERIFY(created->json.contains("\"L\""));
    }

    void compilerEditor()
    {
        auto editor = openEditor(createItem("[]"));
        chooseSource("newSource");
        dragComponent(*editor, ElementType::Compiler, {100, 100});
        QVERIFY(editor->diagram().find(1)->source.isEmpty());
        click(editor.get(), "edit"); // creates the compiler and opens it
        const QString id = editor->diagram().find(1)->source;
        QVERIFY(m_library.find(id));
        auto *compilerEditor = editor->findChild<CompilerEditor *>();
        QVERIFY(compilerEditor && compilerEditor->isVisible());
        QCOMPARE(compilerEditor->definition().id, id);
        QCOMPARE(compilerEditor->definition().name, "Compiler");
        const auto ruleCount = [&] {
            return QJsonDocument::fromJson(m_library.find(id)->json.toUtf8()).object()["bnf"].toArray().size();
        };
        QCOMPARE(ruleCount(), 1);
        click(compilerEditor, "addRule");
        auto *generator = compilerEditor->findChild<QComboBox *>("generator");
        generator->setCurrentIndex(1);
        emit generator->activated(1);
        click(compilerEditor, "closeEditor");
        QVERIFY(editor->findChild<DiagramCanvas *>()->isVisible());
        QCOMPARE(ruleCount(), 2);
        QCOMPARE(m_library.find(id)->generator, "LL1");

        // the element knows the new generator and does not reset it
        QCOMPARE(editor->diagram().find(1)->generator, "LL1");
        clickCanvas(*editor, {400, 400});
        clickCanvas(*editor, {110, 110});
        QCOMPARE(m_library.find(id)->generator, "LL1");
    }

    /// Errors while writing are shown and leave the diagram usable.
    void storageError()
    {
        const Compiler compiler = createCompiler();
        auto editor = openEditor(createItem(chain(compiler)));
        clickCanvas(*editor, {60, 110});
        bool shown = false;
        onDialog([&shown](QDialog *dialog) {
            shown = true;
            dialog->reject();
        });
        QVERIFY(QFile::rename(m_directory.filePath("storage.json"), m_directory.filePath("backup.json")));
        QVERIFY(QDir(m_directory.path()).mkdir("storage.json")); // cannot be replaced by a file
        editor->findChild<QPushButton *>("copy")->click();
        QVERIFY(QDir(m_directory.path()).rmdir("storage.json"));
        QVERIFY(QFile::rename(m_directory.filePath("backup.json"), m_directory.filePath("storage.json")));
        QVERIFY(shown);
        QCOMPARE(editor->diagram().elements().size(), 7);
    }

    void exportAndImport()
    {
        const Compiler compiler = createCompiler();
        Item item = createItem(chain(compiler));
        const QJsonObject file = exportDiagram(item, m_library);
        QCOMPARE(file.keys(), QStringList({"compilers", "description", "diagram", "name"}));
        QCOMPARE(file["compilers"].toArray().size(), 1);
        QCOMPARE(file["compilers"][0]["id"].toString(), compiler.id);
        QCOMPARE(file["compilers"][0]["compiler"].toObject(),
                 QJsonDocument::fromJson(compiler.json.toUtf8()).object());

        const Item imported = importDiagram(file, m_library);
        const QString newId = QJsonDocument::fromJson(imported.json.toUtf8())[0]["source"].toString();
        QVERIFY(newId != compiler.id);
        QCOMPARE(m_library.find(newId)->name, "Length");

        cloneCompilers(item, m_library);
        const QString cloned = QJsonDocument::fromJson(item.json.toUtf8())[0]["source"].toString();
        QVERIFY(cloned != compiler.id && m_library.find(cloned));
        QVERIFY(fails([&] { importDiagram(QJsonObject{{"name", "x"}}, m_library); }));

        // a file without its compiler can still be opened
        QJsonObject incomplete = file;
        incomplete.remove("compilers");
        Diagram diagram(m_library);
        diagram.load(importDiagram(incomplete, m_library).json);
        QCOMPARE(diagram.find(1)->source, "");
    }

    void damagedContent()
    {
        Diagram diagram(m_library);
        QVERIFY(fails([&] { diagram.load("{"); }));
        QVERIFY(fails([&] { diagram.load("[{\"type\":\"unknown\"}]"); }));
        diagram.load("[{\"type\":\"program\",\"id\":1,\"dockedLeft\":7},{\"type\":\"compiler\",\"id\":1}]");
        diagram.select(1);
        diagram.select(1);
        QCOMPARE(runnableElements(diagram, {1, 2, 99}), QList<int>());
    }

    void module()
    {
        const QString path = m_directory.filePath("diagram.json");
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(QJsonDocument(exportDiagram(createItem(chain(createCompiler())), m_library)).toJson());
        file.close();
        std::unique_ptr<Module> module(createCompilersModule(nullptr));
        module->resize(1200, 700);
        module->show();
        module->activate();
        QVERIFY(module->importFile(path));
        auto *editor = module->findChild<DiagramEditor *>();
        QVERIFY(editor);
        QCOMPARE(editor->diagram().elements().size(), 7);
        I18n::instance().setLanguage("EN");
        module->retranslate();
        I18n::instance().setLanguage("DE");
        module->retranslate();
        module->saveAll();
    }
};

QTEST_MAIN(CompilersTest)
#include "test_compilers.moc"
