// Execution of T-diagrams.
#pragma once
#include "diagram.h"
#include "generator/generator.h"

#include <QObject>
#include <QTimer>

class QNetworkAccessManager;

namespace flaci::tdiag {

struct StepResult {
    enum Status { Done, Failed, NotRunnable };
    Status status = NotRunnable;
    QString log;
    QList<int> involved; ///< elements to highlight
    QStringList alerts;  ///< messages of the script for the user
    QByteArray sound;    ///< WAV file played by the script
    QList<generator::ScriptFile> files; ///< saved by the script
    QString copiedText;  ///< for the clipboard, null if there is none
};

/// Runs one program, compiler or interpreter and writes its output to the connected element.
StepResult runElement(Diagram &diagram, int id);

/// Executable elements among `selection` (or below its members) from left to right and top to bottom.
QList<int> runnableElements(const Diagram &diagram, const QList<int> &selection);

/// Removes non-printable characters; such text is also HTML escaped because it may be binary data.
QString logText(const QString &text);

/// Runs elements one after another with a pause between them.
class DiagramRunner : public QObject {
    Q_OBJECT
public:
    explicit DiagramRunner(Diagram &diagram, QObject *parent = nullptr);

    void run(const QList<int> &elements); ///< cancels a run in progress
    void stop();
    QString log() const { return m_log; }
    void setStepDelay(int milliseconds) { m_timer.setInterval(milliseconds); }

signals:
    void logChanged();
    void stepFinished(const QList<int> &involvedElements);
    void alertRequested(const QString &text);
    void soundRequested(const QByteArray &wav);
    void fileRequested(const QString &name, const QByteArray &data);
    void copyRequested(const QString &text);
    void finished();

private:
    void step();
    void finish();
    void addLog(const QString &text);

    Diagram &m_diagram;
    QList<int> m_queue;
    QString m_log;
    QTimer m_timer;
    QNetworkAccessManager *m_network = nullptr;
    int m_downloads = 0;
    int m_run = 0; ///< distinguishes replies belonging to a cancelled run
};

} // namespace flaci::tdiag
