// Runs simulations and plays them step by step.
#pragma once
#include "automatondocument.h"

#include <QObject>

class QTimer;

namespace flaci::automata {

class SimulationPlayer : public QObject {
    Q_OBJECT
public:
    static constexpr int MaxSpeed = 1990;

    explicit SimulationPlayer(AutomatonDocument *document, QObject *parent = nullptr);

    /// Simulates the current input and starts playing; the automaton has to be correct.
    void start();
    void restart(); ///< shows the first configuration again and stays paused
    void play(int trace, int step = 0);
    void pause();
    void resume();
    void next(); ///< a single step while paused
    void stop();  ///< ends playing, e.g. because the input changed
    void clear(); ///< removes the results as well

    void setSpeed(int speed) { m_speed = speed; } ///< 0 .. MaxSpeed
    int speed() const { return m_speed; }
    bool isRunning() const { return m_running; }
    bool isPaused() const { return m_paused; }

    const SimulationResult &result() const { return m_result; }
    const QStringList &input() const { return m_input; } ///< the simulated input
    int trace() const { return m_trace; }
    int step() const { return m_step; }
    bool showsTransition() const { return m_onTransition; }
    const Configuration *configuration() const;     ///< the current one, null without simulation
    const Configuration *shownConfiguration() const; ///< already the next one while a transition is shown

signals:
    void simulated(); ///< new results or cleared
    void updated();   ///< step or mode changed
    void limitReached(const QString &message);

private:
    void simulate();
    void show(int step);
    void advance();

    AutomatonDocument *m_document;
    QTimer *m_timer;
    SimulationResult m_result;
    QStringList m_input;
    int m_speed = 1000;
    int m_trace = 0;
    int m_step = 0;
    bool m_onTransition = false;
    bool m_running = false;
    bool m_paused = false;
};

} // namespace flaci::automata
