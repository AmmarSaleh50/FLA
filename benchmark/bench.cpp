// Measures the C++ version. usage: bench startup|modules|algorithms <workloads.json>
#include "app/mainwindow.h"
#include "core/api.h"
#include "core/ea.h"
#include "core/grammar.h"
#include "core/i18n.h"
#include "core/regexconvert.h"
#include "core/storage.h"
#include "generator/generator.h"
#include "gui/theme.h"
#include "modules/grammars/earley.h"

#include <QApplication>
#include <QDateTime>
#include <QElapsedTimer>
#include <QFile>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <algorithm>
#include <cstdio>
#include <functional>

using namespace flaci;
using namespace flaci::gui;

static void print(const QJsonValue &value)
{
    const QByteArray text = QJsonDocument(QJsonArray{value}).toJson(QJsonDocument::Compact);
    std::printf("RESULT %s\n", text.mid(1, text.size() - 2).constData());
}

static QString states(const Automaton &a) { return QString::number(a.states.size()) + QStringLiteral(" states"); }
static QString length(const QString &s) { return QString::number(s.size()) + QStringLiteral(" characters"); }

static QJsonArray algorithms(const QJsonArray &workloads)
{
    const LayoutSuspender suspender;
    QJsonArray results;
    for (const QJsonValue &load : workloads) {
        const QString op = load["op"].toString();
        const QJsonValue input = load["input"];
        const Automaton automaton = Automaton::fromJson(input.toObject());
        const QString text = input.toString();
        std::function<QString()> f;
        if (op == "neaToDea") f = [&] { return states(neaToDea(automaton)); };
        else if (op == "minimalDEA") f = [&] { return states(minimalDEA(completeDEA(automaton))); };
        else if (op == "eaToRegex") f = [&] { return length(eaToRegex(automaton)); };
        else if (op == "regexToNEA") f = [&] { return states(regexToNEA(text)); };
        else if (op == "cnf") f = [&] { return length(convertGrammarToCNF(text)); };
        else if (op == "checkLL1") f = [&] { checkLL1(parseBNF(text)); return QStringLiteral("object"); };
        else if (op == "lalr") f = [&, d = input.toObject()] { return length(generator::generateLALR(d).code); };
        else if (op == "earley") {
            QStringList tokens;
            for (const QJsonValue &t : input["tokens"].toArray()) tokens.append(t.toString());
            f = [tokens, g = parseBNF(input["rules"].toString())] {
                return grammars::EarleyParser(g.rules, tokens).parse() ? QStringLiteral("true") : QStringLiteral("false"); };
        } else if (op == "parse")
            f = [code = generator::generateLALR(input["definition"].toObject()).code, word = input["text"].toString()] {
                return generator::ScriptRunner().parse(code, word); };
        QElapsedTimer firstTimer;
        firstTimer.start();
        const QString result = f();
        const double first = double(firstTimer.nsecsElapsed()) / 1e6;
        const auto batch = [&f](int n) {
            QElapsedTimer timer;
            timer.start();
            for (int i = 0; i < n; ++i) f();
            return double(timer.nsecsElapsed()) / 1e6;
        };
        int n = 1;
        while (batch(n) < 50 && n < 4096) n *= 2;
        QList<double> samples;
        for (int i = 0; i < 15; ++i) samples.append(batch(n) / n);
        std::sort(samples.begin(), samples.end());
        results.append(QJsonObject{{"name", load["name"]}, {"first", first}, {"ms", samples[7]}, {"min", samples[0]}, {"max", samples[14]}, {"result", result}});
    }
    return results;
}

int main(int argc, char **argv)
{
    QApplication application(argc, argv);
    const QString mode = application.arguments().value(1);
    if (mode == "algorithms") {
        QFile file(application.arguments().value(2));
        if (!file.open(QIODevice::ReadOnly)) return 1;
        print(algorithms(QJsonDocument::fromJson(file.readAll()).array()));
        return 0;
    }
    const QTemporaryDir directory; // as main.cpp, but with empty storage
    Storage::instance().setFile(directory.filePath("storage.json"));
    Api::instance().setServer({});
    applyTheme();
    MainWindow window;
    window.setWindowIcon(QIcon(":/flaci/images/flaciLogo.png"));
    window.show();
    const auto painted = [&window] {
        for (int i = 0; i < 3; ++i) QApplication::processEvents();
        window.repaint();
        QApplication::processEvents();
    };
    painted();
    if (mode == "startup") {
        print(double(QDateTime::currentMSecsSinceEpoch() - qEnvironmentVariable("BENCH_START").toLongLong()));
        return 0;
    }
    QJsonObject result;
    const std::pair<const char *, ModuleId> modules[] = {{"languages", ModuleId::Languages}, {"regexp", ModuleId::RegExp},
        {"grammars", ModuleId::Grammars}, {"automata", ModuleId::Automata}, {"compilers", ModuleId::Compilers}};
    for (const auto &[name, id] : modules) {
        QElapsedTimer timer;
        timer.start();
        window.showModule(id);
        painted();
        result[name] = double(timer.nsecsElapsed()) / 1e6;
    }
    print(result);
    return 0;
}
