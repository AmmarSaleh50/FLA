#include "simulationplayer.h"

#include <QTimer>
#include <ranges>

namespace flaci::automata {

namespace {
constexpr int SlowestStep = 2000; ///< milliseconds per half step
}

SimulationPlayer::SimulationPlayer(AutomatonDocument *document, QObject *parent)
    : QObject(parent), m_document(document), m_timer(new QTimer(this))
{
    m_timer->setSingleShot(true);
    connect(m_timer, &QTimer::timeout, this, &SimulationPlayer::advance);
}

const Configuration *SimulationPlayer::configuration() const
{
    if (m_trace >= m_result.traces.size() || m_step >= m_result.traces[m_trace].items.size())
        return nullptr;
    return &m_result.traces[m_trace].items[m_step];
}

const Configuration *SimulationPlayer::shownConfiguration() const
{
    const Configuration *current = configuration();
    if (current && m_onTransition && m_step + 1 < m_result.traces[m_trace].items.size())
        return current + 1;
    return current;
}

void SimulationPlayer::simulate()
{
    m_timer->stop();
    m_input = m_document->automaton().simulationInput;
    m_result = automata::simulate(m_document->automaton(), m_document->type(), m_input);
    m_document->setAccepted(m_input, m_result.accepted());
    m_trace = 0;
    for (const auto [i, trace] : std::views::enumerate(std::as_const(m_result.traces))) {
        if (trace.accept) {
            m_trace = i;
            break;
        }
    }
    emit simulated();
}

void SimulationPlayer::start()
{
    simulate();
    play(m_trace);
    if (!m_result.message.isEmpty())
        emit limitReached(m_result.message.text());
}

void SimulationPlayer::restart()
{
    simulate();
    m_running = false;
    m_paused = true;
    show(0);
}

void SimulationPlayer::play(int trace, int step)
{
    m_trace = trace;
    m_running = true;
    m_paused = false;
    show(step);
}

/// Shows a configuration and schedules the following one while running.
void SimulationPlayer::show(int step)
{
    m_timer->stop();
    m_step = step;
    m_onTransition = false;
    const Configuration *current = configuration();
    if (!current || current->transition < 0)
        m_running = m_paused = false; // finished
    else if (m_running)
        m_timer->start(SlowestStep - m_speed);
    emit updated();
}

void SimulationPlayer::advance()
{
    if (m_onTransition) {
        show(m_step + 1);
        return;
    }
    m_onTransition = true;
    m_timer->start(SlowestStep - m_speed);
    emit updated();
}

void SimulationPlayer::pause()
{
    m_timer->stop();
    m_running = false;
    m_paused = true;
    emit updated();
}

void SimulationPlayer::resume()
{
    m_running = true;
    m_paused = false;
    show(m_step);
}

void SimulationPlayer::next()
{
    if (!m_paused)
        return;
    show(m_step); // a step still in progress starts again
    const Configuration *current = configuration();
    if (current && current->transition >= 0)
        m_timer->start(SlowestStep - m_speed);
}

void SimulationPlayer::stop()
{
    m_timer->stop();
    m_running = m_paused = m_onTransition = false;
    emit updated();
}

void SimulationPlayer::clear()
{
    m_result = {};
    m_input.clear();
    m_trace = m_step = 0;
    emit simulated();
    stop();
}

} // namespace flaci::automata
