#include "core/account.h"
#include "core/api.h"
#include "core/i18n.h"
#include "core/storage.h"
#include "gui/sharing.h"
#include "gui/theme.h"
#include "accountdialogs.h"
#include "mainwindow.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QTimer>

using namespace flaci;
using namespace flaci::gui;

int main(int argc, char **argv)
{
    QApplication application(argc, argv);
    QApplication::setApplicationName(QStringLiteral("FLACI"));
    QApplication::setApplicationVersion(QStringLiteral("1.0"));

    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption moduleOption(QStringLiteral("module"),
                                          QStringLiteral("languages, regexp, grammars, automata or compilers"),
                                          QStringLiteral("name"));
    const QCommandLineOption storageOption(QStringLiteral("storage"),
                                           QStringLiteral("Use another storage file."), QStringLiteral("file"));
    const QCommandLineOption languageOption(QStringLiteral("lang"), QStringLiteral("DE or EN"),
                                            QStringLiteral("code"));
    const QCommandLineOption screenshotOption(QStringLiteral("screenshot"),
                                              QStringLiteral("Save a picture of the window and quit."),
                                              QStringLiteral("file"));
    const QCommandLineOption serverOption(QStringLiteral("server"),
                                          QStringLiteral("Address of the FLACI server, empty to stay offline."),
                                          QStringLiteral("url"), QStringLiteral("https://flaci.com"));
    parser.addOptions({moduleOption, storageOption, languageOption, screenshotOption, serverOption});
    parser.addPositionalArgument(QStringLiteral("file"),
                                 QStringLiteral("JSON file to open in the module or a web link of an item"),
                                 QStringLiteral("[file]"));
    parser.process(application);

    if (parser.isSet(storageOption))
        Storage::instance().setFile(parser.value(storageOption));
    Api::instance().setServer(parser.value(serverOption));
    applyTheme();
    if (parser.isSet(languageOption))
        I18n::instance().setLanguage(parser.value(languageOption).toUpper());

    MainWindow window;
    window.setWindowIcon(QIcon(QStringLiteral(":/flaci/images/flaciLogo.png")));
    window.show();
    static const QMap<QString, ModuleId> modules{{QStringLiteral("languages"), ModuleId::Languages},
                                                 {QStringLiteral("regexp"), ModuleId::RegExp},
                                                 {QStringLiteral("grammars"), ModuleId::Grammars},
                                                 {QStringLiteral("automata"), ModuleId::Automata},
                                                 {QStringLiteral("compilers"), ModuleId::Compilers}};
    Account::instance().resume();
    const QString argument = parser.positionalArguments().value(0);
    if (parseWeblink(argument))
        window.openWeblink(argument);
    else if (isResetLink(argument))
        QTimer::singleShot(0, &window, [&window, argument] { window.resetPassword(argument); });
    else if (modules.contains(parser.value(moduleOption))) {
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
