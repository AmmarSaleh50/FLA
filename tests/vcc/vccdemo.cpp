// Shows the compiler editor.
// usage: flaci_vccdemo [--preset] [--size WxH] [--press objectName]… [--select rule,alternative]
//                      [--screenshot file.png] [definition.json]
#include "core/storage.h"
#include "gui/rulediagram.h"
#include "gui/theme.h"
#include "modules/vcc/compilereditor.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QPushButton>
#include <QTimer>

using namespace flaci::gui;

namespace {

const char *Example = R"JSON({"globalCode": "// sums and products\nfunction number(text) { return parseFloat(text); }",
 "lex": {"rules": [{"name": "Num", "expression": "[0-9]+(\\.[0-9]+)?"}, {"name": "+", "expression": "\\+"},
  {"name": "*", "expression": "\\*"}, {"name": "(", "expression": "\\("}, {"name": ")", "expression": "\\)"},
  {"name": "IGNORE", "expression": "[ \\t\\r\\n]"}]},
 "bnf": [
  {"name": "e", "rhs": [[[{"name": "e", "type": "nt"}, {"name": "+", "type": "t"}, {"name": "t", "type": "nt"}],
    "$$ = $e + $t; // sum\nif ($$ > 100) {\n    $$ = \"too much\";\n}"], [[{"name": "t", "type": "nt"}], ""]]},
  {"name": "t", "rhs": [[[{"name": "t", "type": "nt"}, {"name": "*", "type": "t"}, {"name": "f", "type": "nt"}],
    "$$ = $t * $f;"], [[{"name": "f", "type": "nt"}], ""]]},
  {"name": "f", "rhs": [[[{"name": "Num", "type": "t"}], "$$ = number($1);"],
    [[{"name": "(", "type": "t"}, {"name": "e", "type": "nt"}, {"name": ")", "type": "t"}], "$$ = $2;"]]}]})JSON";

} // namespace

int main(int argc, char **argv)
{
    QApplication application(argc, argv);
    QCommandLineParser parser;
    parser.addOptions({{"preset", "read only"}, {"size", "", "WxH", "1300x850"}, {"press", "", "name"},
                       {"select", "", "rule,alternative"}, {"screenshot", "", "file"}, {"input", "", "text", "1 + 2 * (3+4)"}});
    parser.addPositionalArgument("definition", "JSON file");
    parser.process(application);
    flaci::Storage::instance().setFile(QDir::temp().filePath("flaci_vccdemo.json"));
    applyTheme();

    CompilerDefinition definition;
    definition.name = "Example";
    definition.preset = parser.isSet("preset");
    definition.lastInput = parser.value("input");
    QByteArray json = Example;
    if (!parser.positionalArguments().isEmpty()) {
        QFile file(parser.positionalArguments().constFirst());
        if (!file.open(QIODevice::ReadOnly))
            return 1;
        json = file.readAll();
    }
    definition.grammar = QJsonDocument::fromJson(json).object();

    CompilerEditor editor(definition);
    const QStringList size = parser.value("size").split('x');
    editor.resize(size.value(0).toInt(), size.value(1).toInt());
    editor.show();
    QObject::connect(&editor, &CompilerEditor::closeRequested, &application, &QApplication::quit);
    if (parser.isSet("select")) {
        const QStringList position = parser.value("select").split(',');
        editor.findChild<RuleDiagram *>()->setSelection(
            {position.value(0).toInt(), position.value(1, "-1").toInt(), position.value(2, "-1").toInt()});
    }
    for (const QString &path : parser.values("press")) { // "panel/button" or "button"
        QWidget *parent = &editor;
        for (const QString &name : path.split('/'))
            if (parent)
                parent = parent->findChild<QWidget *>(name);
        if (auto *button = qobject_cast<QAbstractButton *>(parent); button && button->isVisible())
            button->click();
        QApplication::processEvents();
    }
    if (parser.isSet("screenshot"))
        QTimer::singleShot(400, &editor, [&] { QApplication::exit(editor.grab().save(parser.value("screenshot")) ? 0 : 1); });
    return QApplication::exec();
}
