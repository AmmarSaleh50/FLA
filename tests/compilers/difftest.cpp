// Compares T-diagrams with recorded results of the original (generate_fixtures.js).
#include "core/i18n.h"
#include "modules/compilers/runengine.h"

#include <QFile>
#include <QJsonDocument>
#include <QLoggingCategory>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace flaci;
using namespace flaci::tdiag;

namespace {

QString compact(const QJsonArray &array)
{
    return QString::fromUtf8(QJsonDocument(array).toJson(QJsonDocument::Compact));
}

/// First difference of two lists of objects.
QString difference(const QJsonArray &actual, const QJsonArray &expected)
{
    if (actual == expected)
        return {};
    for (qsizetype i = 0; i < std::max(actual.size(), expected.size()); ++i)
        if (actual.at(i) != expected.at(i))
            return QStringLiteral("element %1\n  actual:   %2\n  expected: %3")
                .arg(i).arg(compact({actual.at(i)}), compact({expected.at(i)}));
    return QStringLiteral("size");
}

/// Messages of the JavaScript engine itself have other words in V8; names of LL(1) functions are random.
QString comparable(QString text)
{
    static const QRegularExpression names(QStringLiteral("(rule_[A-Za-z_]+)[0-9]+"));
    static const QRegularExpression messages(QStringLiteral("(SyntaxError|ReferenceError|TypeError): [^\n]*?( ?)(\n|$)"));
    text.replace(names, QStringLiteral("\\1#"));
    return text.replace(messages, QStringLiteral("\\1\\2\\3"));
}

} // namespace

class DiffTest : public QObject {
    Q_OBJECT

private:
    QTemporaryDir m_directory;
    QJsonObject m_fixtures;
    CompilerLibrary m_library;

    /// Calls `compare` for all cases of one kind; it returns a description of the first deviation.
    template <typename F> void compareAll(const char *op, F compare)
    {
        int count = 0, failed = 0;
        for (const QJsonValue &value : m_fixtures["cases"].toArray()) {
            if (value["op"].toString() != QLatin1String(op))
                continue;
            ++count;
            const QString problem = compare(value["args"].toObject(), value["result"]);
            if (!problem.isEmpty() && ++failed <= 5)
                qWarning().noquote() << op << count << problem << "\n  input:" << compact({value["args"]});
        }
        qInfo("%s: %d of %d cases match", op, count - failed, count);
        QVERIFY(count > 0);
        QCOMPARE(failed, 0);
    }

private slots:
    void initTestCase()
    {
        QFile file(qEnvironmentVariable("FLACI_FIXTURES"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        m_fixtures = QJsonDocument::fromJson(file.readAll()).object();
        QLoggingCategory::setFilterRules("qt.qml.usedbeforedeclared=false"); // Scheme interpreter
        Storage::instance().setFile(m_directory.filePath("storage.json"));
        Storage::instance().setValue("localCompilers", compact(m_fixtures["compilers"].toArray()));
        I18n::instance().setLanguage("DE");
    }

    void reconnect()
    {
        compareAll("reconnect", [this](const QJsonObject &args, const QJsonValue &expected) {
            Diagram diagram(m_library);
            // load() connects the elements, so they are inserted far from each other
            QJsonArray scattered;
            for (const QJsonValue &value : args["elements"].toArray()) {
                QJsonObject element = value.toObject();
                element["x"] = 10000 * (scattered.size() + 1);
                scattered.append(element);
            }
            diagram.load(compact(scattered));
            for (const QJsonValue &value : args["elements"].toArray()) {
                Element *element = diagram.find(value["id"].toInt());
                element->x = value["x"].toDouble();
                element->source = value["source"].toString();
            }
            diagram.setNewElement(args["newElement"].toInt());
            diagram.reconnectElements();
            // the original keeps generated code in memory, toJson() leaves it out
            QJsonArray actual, wanted;
            for (const Element &element : diagram.elements()) {
                QJsonObject object = element.toJson();
                if (!element.code.isNull())
                    object["code"] = element.code;
                actual.append(object);
            }
            return difference(actual, expected.toArray());
        });
    }

    void load()
    {
        compareAll("load", [this](const QJsonObject &args, const QJsonValue &expected) {
            Diagram diagram(m_library);
            diagram.load(compact(args["elements"].toArray()));
            return difference(diagram.toJsonArray(), expected.toArray());
        });
    }

    void edit()
    {
        const QString compilers = Storage::instance().value("localCompilers");
        compareAll("edit", [&](const QJsonObject &args, const QJsonValue &steps) {
            Storage::instance().setValue("localCompilers", compilers);
            Diagram diagram(m_library);
            diagram.load(compact(args["elements"].toArray()));
            int number = 0;
            for (const QJsonValue &step : steps.toArray()) {
                ++number;
                const QString op = step["op"].toString();
                if (op == "select") {
                    diagram.select(step["id"].toInt());
                } else if (op == "unselect") {
                    diagram.clearSelection();
                } else if (op == "copy") {
                    diagram.copySelected();
                } else if (op == "delete") {
                    diagram.removeSelected();
                } else if (op == "undo") {
                    diagram.undo();
                } else if (op == "redo") {
                    diagram.redo();
                } else if (op == "move") {
                    for (int id : diagram.selection()) {
                        diagram.find(id)->x += step["dx"].toDouble();
                        diagram.find(id)->y += step["dy"].toDouble();
                    }
                    diagram.refresh();
                    diagram.addUndoStep();
                }
                QJsonArray elements;
                for (const QJsonValue &value : diagram.toJsonArray()) {
                    QJsonObject element = value.toObject();
                    if (const auto compiler = m_library.find(element["source"].toString()))
                        element["source"] = compiler->name;
                    elements.append(element);
                }
                QString problem = difference(elements, step["elements"].toArray());
                QJsonArray selection;
                for (int id : diagram.selection())
                    selection.append(id);
                if (selection != step["selection"].toArray())
                    problem += " selection " + compact(selection) + " expected " + compact(step["selection"].toArray());
                if (!problem.isEmpty())
                    return QString("step %1 (%2): %3").arg(number).arg(op, problem);
            }
            return QString();
        });
        Storage::instance().setValue("localCompilers", compilers);
    }

    void run()
    {
        compareAll("run", [this](const QJsonObject &args, const QJsonValue &expected) {
            Diagram diagram(m_library);
            diagram.load(compact(args["elements"].toArray()));
            QList<int> selection;
            for (const QJsonValue &id : args["selected"].toArray())
                selection.append(id.toInt());
            DiagramRunner runner(diagram);
            runner.setStepDelay(0);
            QSignalSpy finished(&runner, &DiagramRunner::finished);
            runner.run(runnableElements(diagram, selection));
            if (finished.isEmpty() && !finished.wait(30000))
                return QStringLiteral("not finished");
            const QString log = comparable(runner.log());
            QString wantedLog = comparable(expected["log"].toString());
            if (wantedLog.isEmpty()) // the original never finishes such a run
                wantedLog = T("TDIAG.NORUNNABLECONTENT");
            if (log != wantedLog)
                return QStringLiteral("log\n--- actual\n%1\n--- expected\n%2\n---").arg(log, wantedLog);
            for (const QJsonValue &value : expected["code"].toArray()) {
                const QString code = comparable(diagram.find(value["id"].toInt())->code);
                const QString wanted = comparable(value["code"].toString());
                if (code == wanted)
                    continue;
                qsizetype i = 0;
                while (i < code.size() && i < wanted.size() && code[i] == wanted[i])
                    ++i;
                return QStringLiteral("code of %1 at %2\n  actual:   %3\n  expected: %4").arg(value["id"].toInt())
                    .arg(i).arg(code.mid(std::max<qsizetype>(0, i - 40), 200), wanted.mid(std::max<qsizetype>(0, i - 40), 200));
            }
            return QString();
        });
    }
};

QTEST_MAIN(DiffTest)
#include "difftest.moc"
