#include "generator.h"
#include "scripthost.h"

#include <QJSEngine>
#include <QMutex>
#include <QThread>

namespace flaci::generator {

namespace {

constexpr uint StackSize = 64 * 1024 * 1024; // recursion of interpreters written in JavaScript

/// One call of a function of ScriptPrelude in an engine of its own, so scripts cannot affect each other.
class Job {
public:
    Job(const QString &function, const QStringList &arguments) : m_function(function), m_arguments(arguments) {}

    /// Runs in the worker thread.
    void execute()
    {
        QJSEngine engine;
        if (!publish(&engine))
            return;
        ScriptHost host;
        QJSEngine::setObjectOwnership(&host, QJSEngine::CppOwnership);
        const QJSValue functions = engine.evaluate(QString::fromUtf8(ScriptPrelude))
                                       .call({engine.newQObject(&host), engine.globalObject()});
        QJSValueList arguments;
        for (const QString &argument : std::as_const(m_arguments))
            arguments.append(argument);
        const QJSValue result = functions.property(m_function).call(arguments);
        m_failed = !result.isArray() || result.property(0).toBool();
        m_text = (result.isArray() ? result.property(1) : result).toString();
        m_alerts = host.alerts();
        m_files = host.files();
        m_copied = host.copiedText();
        m_finished = publish(nullptr);
        m_sound = host.audio().render([this] {
            const QMutexLocker lock(&m_mutex);
            return m_interrupted;
        });
    }

    void interrupt()
    {
        const QMutexLocker lock(&m_mutex);
        m_interrupted = true;
        if (m_engine)
            m_engine->setInterrupted(true);
    }

    QString result(int limit) const
    {
        if (!m_finished)
            throw Error(QStringLiteral("Error: The script was stopped after %1 s.").arg(js::number(limit / 1000.0)));
        if (m_failed)
            throw Error(m_text);
        return m_text;
    }
    const QStringList &alerts() const { return m_alerts; }
    const QByteArray &sound() const { return m_sound; }
    const QList<ScriptFile> &files() const { return m_files; }
    const QString &copiedText() const { return m_copied; }

private:
    bool publish(QJSEngine *engine)
    {
        const QMutexLocker lock(&m_mutex);
        m_engine = engine;
        return !m_interrupted;
    }

    QString m_function;
    QStringList m_arguments;
    QMutex m_mutex;
    QJSEngine *m_engine = nullptr;
    bool m_interrupted = false;
    bool m_finished = false; ///< the script itself, not the calculation of its sound
    bool m_failed = false;
    QString m_text;
    QStringList m_alerts;
    QByteArray m_sound;
    QList<ScriptFile> m_files;
    QString m_copied;
};

} // namespace

struct ScriptRunner::Private {
    int limit = 10000;
    QStringList alerts;
    QByteArray sound;
    QList<ScriptFile> files;
    QString copied;

    QString call(const QString &function, const QStringList &arguments)
    {
        Job job(function, arguments);
        const std::unique_ptr<QThread> thread(QThread::create([&job] { job.execute(); }));
        thread->setStackSize(StackSize);
        thread->start();
        if (!thread->wait(limit)) {
            job.interrupt();
            thread->wait();
        }
        alerts = job.alerts();
        sound = job.sound();
        files = job.files();
        copied = job.copiedText();
        return job.result(limit);
    }
};

ScriptRunner::ScriptRunner() : d(std::make_unique<Private>()) {}
ScriptRunner::~ScriptRunner() = default;

QString ScriptRunner::run(const QString &body, const QString &input, const QString &argument)
{
    return d->call(QStringLiteral("run"), {body, input, argument});
}

QString ScriptRunner::parse(const QString &code, const QString &input)
{
    return run(code + QLatin1String("\nreturn parser.parse(input);"), input);
}

QString ScriptRunner::scan(const QString &code, const QString &input)
{
    return d->call(QStringLiteral("scan"), {code, input});
}

void ScriptRunner::setTimeLimit(int milliseconds) { d->limit = milliseconds; }

QStringList ScriptRunner::alerts() const { return d->alerts; }

const QList<ScriptFile> &ScriptRunner::files() const { return d->files; }

const QString &ScriptRunner::copiedText() const { return d->copied; }

QByteArray ScriptRunner::sound() const { return d->sound; }

} // namespace flaci::generator
