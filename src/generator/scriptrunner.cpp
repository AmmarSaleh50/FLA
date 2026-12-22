#include "generator.h"
#include "scripthost.h"

#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QJSEngine>
#include <QMutex>
#include <QThread>
#include <QWaitCondition>
#include <memory>

namespace flaci::generator {

namespace {

constexpr uint StackSize = 64 * 1024 * 1024; // recursion of interpreters written in JavaScript
constexpr int IdleTime = 20000;              // ms until an unused engine and its stack are released

/// Engine with everything a program may use. It is only used once, so programs cannot affect each other.
struct Environment {
    Environment()
    {
        QJSEngine::setObjectOwnership(&host, QJSEngine::CppOwnership);
        functions = engine.evaluate(QString::fromUtf8(ScriptPrelude)).call({engine.newQObject(&host), engine.globalObject()});
        engine.globalObject().property(QStringLiteral("flaciParser")); // is loaded on first use
    }

    ScriptHost host;
    QJSEngine engine;
    QJSValue functions;
};

/// One call of a function of ScriptPrelude.
class Job {
public:
    Job(const QString &function, const QStringList &arguments) : m_function(function), m_arguments(arguments) {}

    /// Runs in the worker thread.
    void execute(Environment &environment)
    {
        if (!publish(&environment.engine))
            return;
        const ScriptHost &host = environment.host;
        QJSValueList arguments;
        for (const QString &argument : std::as_const(m_arguments))
            arguments.append(argument);
        const QJSValue result = environment.functions.property(m_function).call(arguments);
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

/// Thread which prepares an environment, runs one job in it and prepares the next one. It ends when it is not used.
class Worker {
public:
    Worker()
    {
        m_thread.reset(QThread::create([this] { work(); }));
        m_thread->setStackSize(StackSize);
        m_thread->start();
    }
    ~Worker()
    {
        {
            const QMutexLocker lock(&m_mutex);
            m_stopping = true;
            m_changed.wakeAll();
        }
        m_thread->wait();
    }

    /// Runs the job; it is interrupted after the time limit. False if the thread has ended already.
    bool run(Job &job, int limit)
    {
        QMutexLocker lock(&m_mutex);
        if (m_ended)
            return false;
        m_job = &job;
        m_changed.wakeAll();
        for (QDeadlineTimer deadline(limit); m_job;) {
            if (m_changed.wait(&m_mutex, deadline))
                continue;
            lock.unlock();
            job.interrupt();
            lock.relock();
            deadline = QDeadlineTimer(QDeadlineTimer::Forever);
        }
        return true;
    }

private:
    void work()
    {
        while (true) {
            {
                Environment environment;
                QMutexLocker lock(&m_mutex);
                const QDeadlineTimer idle(IdleTime);
                while (!m_job && !m_stopping && m_changed.wait(&m_mutex, idle)) {}
                if (!m_job) {
                    m_ended = true;
                    return;
                }
                lock.unlock();
                m_job->execute(environment);
                lock.relock();
                m_job = nullptr;
                m_changed.wakeAll();
            }
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        }
    }

    std::unique_ptr<QThread> m_thread;
    QMutex m_mutex;
    QWaitCondition m_changed;
    Job *m_job = nullptr;
    bool m_stopping = false;
    bool m_ended = false;
};

/// Keeps one worker after its first use, so the next program does not have to wait for the environment.
class Standby {
public:
    static std::unique_ptr<Worker> take()
    {
        {
            const QMutexLocker lock(&s_mutex);
            if (s_worker)
                return std::move(s_worker);
        }
        return std::make_unique<Worker>();
    }
    static void giveBack(std::unique_ptr<Worker> worker)
    {
        const QMutexLocker lock(&s_mutex);
        if (s_worker || !QCoreApplication::instance() || QCoreApplication::closingDown())
            return;
        if (!s_registered) {
            s_registered = true;
            qAddPostRoutine([] { // engines must not outlive the application
                const QMutexLocker lock(&s_mutex);
                s_worker.reset();
                s_registered = false;
            });
        }
        s_worker = std::move(worker);
    }

private:
    inline static QMutex s_mutex;
    inline static std::unique_ptr<Worker> s_worker;
    inline static bool s_registered = false;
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
        std::unique_ptr<Worker> worker = Standby::take();
        while (!worker->run(job, limit))
            worker = std::make_unique<Worker>();
        Standby::giveBack(std::move(worker));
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
