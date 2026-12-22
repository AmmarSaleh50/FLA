// Right panel: input word, controls of the simulation and the last inputs.
#pragma once
#include "simulationplayer.h"

#include <QScrollArea>

class QPushButton;
class QVBoxLayout;

namespace flaci::automata {

class WordView;

class SimulationPanel : public QScrollArea {
    Q_OBJECT
public:
    SimulationPanel(AutomatonDocument *document, SimulationPlayer *player, QWidget *parent = nullptr);

    bool isKeyboardOpen() const { return m_keyboard->isVisibleTo(this); }
    void closeKeyboard(); ///< remembers the input as the original does

signals:
    void startRequested();
    void restartRequested();
    void randomRequested();
    void checkRequested(const QList<QStringList> &inputs); ///< asks whether the inputs are accepted

private:
    QWidget *createInputRow();
    QWidget *createControls();
    QWidget *createSpeedSlider();
    void setInput(const QStringList &input);
    void refreshInput();
    void refreshKeyboard();
    void refreshControls();
    void refreshLastInputs();

    AutomatonDocument *m_document;
    SimulationPlayer *m_player;
    WordView *m_word;
    QWidget *m_addButton;
    QWidget *m_clearButton;
    QScrollArea *m_keyboard;
    QPushButton *m_start;
    QPushButton *m_pause;
    QPushButton *m_resume;
    QPushButton *m_next;
    QPushButton *m_restart;
    QWidget *m_lastInputs = nullptr;
    QVBoxLayout *m_layout;
};

} // namespace flaci::automata
