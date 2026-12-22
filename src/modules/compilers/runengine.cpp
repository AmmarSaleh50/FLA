#include "runengine.h"
#include "core/i18n.h"
#include "generator/generator.h"
#include "predefined_data.h"

#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>

namespace flaci::tdiag {

namespace {

constexpr int StepDelay = 750;
constexpr int DownloadTimeout = 15000;
const QString LALR = QStringLiteral("LALR");
const QString RunParser = QStringLiteral("\nreturn parser.parse(input);");

/// Text for compilers in log messages, e.g. "(A ⇒ B, JS)".
QString compilerLabel(const Element &e)
{
    return QStringLiteral("(%1 ⇒ %2, %3)").arg(e.input, e.output, e.written);
}
QString programLabel(const Element &e) { return QStringLiteral("(%1, %2)").arg(e.name, e.written); }

bool isGeneratedParser(const QString &text)
{
    return text.contains(QLatin1String("Jison generated parser"))
        || text.contains(QLatin1String("FLACI generated parser"));
}

QString generatorOf(const Element &e, const QString &fallback = LALR)
{
    return e.generator.isEmpty() ? fallback : e.generator;
}

QJsonObject parseDefinition(const QString &json)
{
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(json.toUtf8(), &error);
    if (!document.isObject())
        throw Error(QStringLiteral("SyntaxError: ")
                    + (error.error == QJsonParseError::NoError ? T("ERRORS.FILEREADERROR") : error.errorString()));
    return document.object();
}

class Step {
public:
    Step(Diagram &diagram, Element &element) : m_diagram(diagram), m_element(element) {}

    StepResult run()
    {
        m_result.involved.append(m_element.id);
        switch (m_element.type) {
        case ElementType::Program: runProgram(); break;
        case ElementType::Compiler: runCompilerElement(); break;
        case ElementType::Interpreter: runInterpreterElement(); break;
        default: break;
        }
        m_result.log = m_log.join(QStringLiteral(" \n"));
        return m_result;
    }

private:
    void log(const char *key, const QHash<QString, QString> &parameters = {}) { m_log.append(T(key, parameters)); }
    void logOutput(const QString &output) { m_log.append(T("TDIAG.OUTPUT") + QLatin1Char('\n') + output); }

    void logUse(const Element &e)
    {
        if (e.type == ElementType::Compiler)
            log("TDIAG.LOGCOMPILERUSE", {{"COMPILER", compilerLabel(e)}});
        else if (e.type == ElementType::Interpreter)
            log("TDIAG.LOGINTERPRETERUSE", {{"INTERPRETER", e.input}});
        else if (e.type == ElementType::Program)
            log("TDIAG.LOGPROGRAMUSE", {{"PROGRAM", programLabel(e)}});
    }

    /// Makes the definition of a compiler available as its code.
    void loadDefinition(Element &e)
    {
        if (!e.isTranslator() || e.source.isEmpty())
            return;
        const std::optional<Compiler> compiler = m_diagram.library().find(e.source);
        e.code = compiler && e.written == QLatin1String("TDL") ? compiler->json : QStringLiteral("");
    }

    void placeOutput(const Element &from, const QString &output)
    {
        m_result.status = StepResult::Done;
        Element *target = m_diagram.find(from.dockedRight);
        if (!target)
            return;
        const bool noResult = output.isEmpty() || output == QLatin1String("undefined");
        target->code = noResult ? QStringLiteral("") : output;
        m_result.involved.append(target->id);
        switch (target->type) {
        case ElementType::Compiler: log("TDIAG.LOGWRITECOMPILER", {{"COMPILER", compilerLabel(*target)}}); break;
        case ElementType::Interpreter: log("TDIAG.LOGWRITEINTERPRETER", {{"INTERPRETER", target->input}}); break;
        case ElementType::Program: log("TDIAG.LOGWRITEPROGRAM", {{"PROGRAM", programLabel(*target)}}); break;
        case ElementType::Io: log("TDIAG.LOGWRITEIO", {{"NAME", target->name}}); break;
        case ElementType::Comment: break;
        }
    }

    /// Runs the code of an element; an exception is its output.
    QString runCode(const QString &code, const QString &input, const QString &argument = {})
    {
        QString output;
        try {
            output = runScript(code, input, argument);
        } catch (const Error &error) {
            output = error.text;
        }
        logOutput(output);
        return output;
    }

    /// Runs the definition referenced by `m_element` and writes the output next to `outputFrom`.
    void runDefinition(const Element &outputFrom, const QString &input, const QString &generatorName,
                       const QString &argument)
    {
        const Element &e = m_element;
        if (e.type == ElementType::Compiler)
            log("TDIAG.LOGCOMPILERRUN", {{"COMPILER", compilerLabel(e)}});
        else
            log("TDIAG.LOGINTERPRETERRUN", {{"INTERPRETER", e.input}});
        const std::optional<Compiler> compiler = m_diagram.library().find(e.source);
        if (!compiler)
            return;
        QString output;
        try {
            if (compiler->id == QLatin1String("vcc")) {
                output = compileDefinition(input, generatorName);
            } else {
                const generator::Result parser = generator::generateLALR(parseDefinition(compiler->json));
                output = runScript(parser.code + RunParser, input, argument);
            }
        } catch (const Error &error) {
            m_result.status = StepResult::Failed;
            m_log.append(T("ERROR") + QStringLiteral(": ") + error.text + QLatin1Char('\n'));
            return;
        }
        if (isGeneratedParser(output))
            logGeneratedParser(*compiler);
        else
            logOutput(output);
        placeOutput(outputFrom, output);
    }

    /// A null `argument` is passed as undefined.
    QString runScript(const QString &code, const QString &input, const QString &argument)
    {
        generator::ScriptRunner runner;
        try {
            const QString body = argument.isNull() ? QStringLiteral("argument = undefined; ") + code : code;
            const QString output = runner.run(body, input, argument);
            m_result.alerts += runner.alerts();
            m_result.sound = runner.sound();
            m_result.files = runner.files();
            m_result.copiedText = runner.copiedText();
            return output;
        } catch (const Error &) {
            m_result.alerts += runner.alerts();
            throw;
        }
    }

    /// The TDL compiler: its input is a compiler definition, its output a parser. It is not run as JavaScript
    /// because its own copy of the grammar conversion loses the result of the start rule.
    static QString compileDefinition(const QString &input, const QString &generatorName)
    {
        const QJsonObject definition = parseDefinition(input);
        if (generatorName == QLatin1String("LL1"))
            return generator::generateLL1(definition);
        try {
            return generator::generateLALR(definition).code;
        } catch (const Error &error) {
            return QStringLiteral("ERROR") + error.text;
        }
    }

    void logGeneratedParser(const Compiler &compiler)
    {
        const Element *target = m_diagram.find(m_element.dockedRight);
        const QString input = target ? target->input : compiler.inputLanguage;
        const QString output = target ? target->output : compiler.outputLanguage;
        const bool interpreter = target ? target->type == ElementType::Interpreter : compiler.isInterpreter();
        // the key is misspelled in the translation files
        const QString text = interpreter
            ? T("TDIAG.LOGOUTPUTINTERPETERVCC", {{"INTERPRETER", input}})
            : T("TDIAG.LOGOUTPUTCOMPILERVCC", {{"COMPILER", input + QStringLiteral(" ⇒ ") + output}});
        m_log.append(T("TDIAG.OUTPUT") + text);
    }

    void runProgram()
    {
        if (m_element.code.isEmpty())
            return;
        QString input;
        if (const Element *left = m_diagram.find(m_element.dockedLeft)) {
            input = left->code;
            m_result.involved.append(left->id);
            if (left->type == ElementType::Io)
                log("TDIAG.LOGUSEIO", {{"NAME", left->name}});
        }
        log("TDIAG.LOGRUNPROGRAM", {{"NAME", m_element.name}});
        placeOutput(m_element, runCode(m_element.code, input));
    }

    bool hasDefinition() const
    {
        return !m_element.source.isEmpty() && (!m_element.isExecutable() || m_element.isPreset());
    }

    void runCompilerElement()
    {
        QString input;
        QString generatorName = LALR;
        if (Element *left = m_diagram.find(m_element.dockedLeft)) {
            loadDefinition(*left);
            input = left->code;
            generatorName = generatorOf(*left);
            m_result.involved.append(left->id);
            logUse(*left);
        }
        if (hasDefinition()) {
            runDefinition(m_element, input, generatorName, {});
        } else if (!m_element.code.isEmpty()) {
            log("TDIAG.LOGCOMPILERRUN", {{"COMPILER", compilerLabel(m_element)}});
            placeOutput(m_element, runCode(m_element.code + RunParser, input));
        }
    }

    void runInterpreterElement()
    {
        Element *top = m_diagram.find(m_element.dockedTop);
        if (!top)
            return;
        loadDefinition(*top);
        QString generatorName = generatorOf(*top);
        m_result.involved.append(top->id);
        QString argument = QStringLiteral(""); // input of the interpreted program
        if (Element *left = m_diagram.find(top->dockedLeft)) {
            loadDefinition(*left);
            argument = left->code;
            generatorName = generatorOf(*left, generatorName);
            m_result.involved.append(left->id);
            logUse(*left);
        }
        if (top->type == ElementType::Interpreter) {
            const Element *program = m_diagram.find(top->dockedTop);
            if (program && program->type == ElementType::Program) {
                argument = program->code;
                m_result.involved.append(program->id);
                logUse(*program);
            }
        }
        logUse(*top);
        if (hasDefinition()) {
            runDefinition(*top, top->code, generatorName, argument);
        } else if (!m_element.code.isEmpty()) {
            log("TDIAG.LOGRUNELEMENT", {{"NAME", m_element.name}});
            placeOutput(*top, runCode(m_element.code + RunParser, top->code, argument));
        }
    }

    Diagram &m_diagram;
    Element &m_element;
    QStringList m_log;
    StepResult m_result;
};

} // namespace

StepResult runElement(Diagram &diagram, int id)
{
    Element *element = diagram.find(id);
    return element ? Step(diagram, *element).run() : StepResult();
}

QList<int> runnableElements(const Diagram &diagram, const QList<int> &selection)
{
    QList<const Element *> picked;
    const auto pick = [&picked](const Element *element) {
        if (!picked.contains(element))
            picked.append(element);
    };
    for (int id : selection) {
        const Element *element = diagram.find(id);
        if (!element)
            continue;
        if (!element->dockedBottom) {
            if (element->isExecutable())
                pick(element);
            continue;
        }
        const Element *below = diagram.find(element->dockedBottom);
        for (int level = 0; below && level < 2; ++level) {
            if (below->isExecutable() && (!below->code.isEmpty() || below->isPreset()))
                pick(below);
            below = diagram.find(below->dockedBottom);
        }
    }
    std::stable_sort(picked.begin(), picked.end(), [](const Element *a, const Element *b) {
        return a->x != b->x ? a->x < b->x : a->y < b->y;
    });
    QList<int> ids;
    for (const Element *element : std::as_const(picked))
        ids.append(element->id);
    return ids;
}

QString logText(const QString &text)
{
    QString result = text;
    result.removeIf([](QChar c) { return isNonPrintable(c.unicode()); });
    if (result.size() == text.size())
        return text;
    return result.toHtmlEscaped().replace(QLatin1Char('\''), QStringLiteral("&#039;"));
}

// --- DiagramRunner -------------------------------------------------------------------------------

DiagramRunner::DiagramRunner(Diagram &diagram, QObject *parent) : QObject(parent), m_diagram(diagram)
{
    m_timer.setSingleShot(true);
    m_timer.setInterval(StepDelay);
    connect(&m_timer, &QTimer::timeout, this, &DiagramRunner::step);
}

void DiagramRunner::stop()
{
    m_timer.stop();
    m_queue.clear();
    m_downloads = 0;
    ++m_run;
}

void DiagramRunner::run(const QList<int> &elements)
{
    stop();
    m_queue = elements;
    m_log.clear();
    emit logChanged();

    for (const Element &element : m_diagram.elements()) {
        const QUrl url(element.fromURL.trimmed());
        if (url.scheme() != QLatin1String("http") && url.scheme() != QLatin1String("https"))
            continue;
        if (!m_network)
            m_network = new QNetworkAccessManager(this);
        QNetworkRequest request(url);
        request.setTransferTimeout(DownloadTimeout);
        QNetworkReply *reply = m_network->get(request);
        ++m_downloads;
        connect(reply, &QNetworkReply::finished, this, [this, reply, id = element.id, run = m_run] {
            reply->deleteLater();
            if (run != m_run)
                return;
            // without a connection the code loaded last is used
            if (Element *target = m_diagram.find(id); target && reply->error() == QNetworkReply::NoError)
                target->code = QString::fromUtf8(reply->readAll());
            if (--m_downloads == 0)
                step();
        });
    }
    if (m_downloads == 0)
        step();
}

void DiagramRunner::step()
{
    // elements without content are skipped at once
    while (!m_queue.isEmpty()) {
        const StepResult result = runElement(m_diagram, m_queue.takeFirst());
        if (result.status == StepResult::NotRunnable)
            continue;
        addLog(result.log);
        emit stepFinished(result.involved);
        if (!result.sound.isEmpty())
            emit soundRequested(result.sound);
        if (!result.copiedText.isNull())
            emit copyRequested(result.copiedText);
        for (const generator::ScriptFile &file : result.files)
            emit fileRequested(file.name, file.data);
        for (const QString &text : result.alerts)
            emit alertRequested(text);
        if (result.status == StepResult::Failed)
            break;
        m_timer.start();
        return;
    }
    finish();
}

void DiagramRunner::finish()
{
    m_queue.clear();
    if (m_log.isEmpty()) {
        m_log = T("TDIAG.NORUNNABLECONTENT");
        emit logChanged();
    }
    emit finished();
}

void DiagramRunner::addLog(const QString &text)
{
    if (!m_log.isEmpty())
        m_log += QLatin1Char('\n');
    m_log += logText(text);
    emit logChanged();
}

} // namespace flaci::tdiag
