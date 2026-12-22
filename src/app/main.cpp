#include "core/i18n.h"
#include "core/storage.h"
#include "gui/theme.h"
#include "appicon.h"
#include "mainwindow.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QTimer>

using namespace flaci;
using namespace flaci::gui;

int main(int argc, char **argv)
{
    QApplication application(argc, argv);
    QApplication::setApplicationName(QStringLiteral("FLACI")); // same storage as the full program
    QApplication::setApplicationVersion(QStringLiteral(FLA_VERSION));

    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption moduleOption(QStringLiteral("module"),
                                          QStringLiteral("languages, regexp, grammars or automata"),
                                          QStringLiteral("name"));
    const QCommandLineOption storageOption(QStringLiteral("storage"),
                                           QStringLiteral("Use another storage file."), QStringLiteral("file"));
    const QCommandLineOption languageOption(QStringLiteral("lang"), QStringLiteral("DE or EN"),
                                            QStringLiteral("code"));
    const QCommandLineOption screenshotOption(QStringLiteral("screenshot"),
                                              QStringLiteral("Save a picture of the window and quit."),
                                              QStringLiteral("file"));
    parser.addOptions({moduleOption, storageOption, languageOption, screenshotOption});
    parser.addPositionalArgument(QStringLiteral("file"),
                                 QStringLiteral("JSON file to open in the module"),
                                 QStringLiteral("[file]"));
    parser.process(application);

    if (parser.isSet(storageOption))
        Storage::instance().setFile(parser.value(storageOption));
    applyTheme();
    applyAppIcon();
    if (parser.isSet(languageOption))
        I18n::instance().setLanguage(parser.value(languageOption).toUpper());

    MainWindow window;
    window.show();
    static const QMap<QString, ModuleId> modules{{QStringLiteral("languages"), ModuleId::Languages},
                                                 {QStringLiteral("regexp"), ModuleId::RegExp},
                                                 {QStringLiteral("grammars"), ModuleId::Grammars},
                                                 {QStringLiteral("automata"), ModuleId::Automata}};
    const QString argument = parser.positionalArguments().value(0);
    if (modules.contains(parser.value(moduleOption))) {
        Module *module = window.showModule(modules.value(parser.value(moduleOption)));
        if (!argument.isEmpty())
            module->importFile(argument);
    }
    if (parser.isSet(screenshotOption)) {
        QTimer::singleShot(700, &window, [&] {
            const bool saved = window.grab().save(parser.value(screenshotOption));
            QApplication::exit(saved ? 0 : 1);
        });
    }
    return QApplication::exec();
}
