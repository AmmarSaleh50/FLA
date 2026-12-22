// Editor tab of one automaton: tool bar, panels, canvas, simulation and transformations.
#pragma once
#include "automatondocument.h"
#include "gui/documentmodule.h"

#include <QPointer>

class QLabel;
class QMenu;
class QToolButton;

namespace flaci::automata {

class AlphabetPanel;
class CanvasView;
class DefinitionPanel;
class SimulationPanel;
class SimulationPlayer;
class StackView;
class StatePopup;
class TapeView;
class TraceView;
class TransitionPopup;
class ZoomBar;

class AutomatonEditor : public gui::DocumentEditor {
    Q_OBJECT
public:
    AutomatonEditor(const Item &item, const ItemStore &store, QWidget *parent = nullptr);

    void save() override;
    void activated() override;
    void retranslate() override;

    AutomatonDocument *document() { return &m_document; }
    SimulationPlayer *player() { return m_player; }

    void setSimulationVisible(bool visible);
    void startSimulation();
    /// Opens the results of transformations; public for the tests.
    void convertToDEA();
    void convertToNEA();
    void convertToGrammar();
    void minimise();
    void combineWith(const Automaton &other);

protected:
    void keyPressEvent(QKeyEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    enum SidePage { NoPage = -1, DefinitionPage, AlphabetPage };

    // user interface
    void build();
    QWidget *createToolBar();
    QToolButton *addTool(QWidget *bar, const QIcon &icon, const QString &toolTip, const QString &text = {});
    void fillMenus(QMenu *transformations, QMenu *conversions);
    void addMenuEntry(QMenu *menu, const char *textKey, void (AutomatonEditor::*action)(), bool hasHint = true);
    QWidget *createWorkArea();
    void showSidePage(int page);
    void layoutOverlays();
    void updateToolBar();
    void updatePlaying();
    void openStatePopup(int state, const QPoint &globalPosition);
    void openTransitionPopup(const TransitionRef &transition, const QPoint &globalPosition);
    void closePopups();
    void showHint(const QString &text);
    void showMessage(const QString &text);
    void documentChanged(AutomatonDocument::Change change);

    // actions
    bool ensureCorrect(); ///< complains if the automaton has errors
    void checkVerbose();
    void askComplete();
    void complete();
    void partialityChanged();
    void autoLayoutAll();
    void editDeltaTable();
    void removeEpsilon();
    void optimise();
    void combine();
    void toSixTuple();
    void showRegex();
    void showLatex();
    void downloadSvg();
    void downloadPng();
    void randomiseInput();
    void checkInputs(const QList<QStringList> &inputs);
    void guarded(const std::function<void()> &action); ///< shows errors
    void replaceBy(const std::function<Automaton(const Automaton &)> &transformation);
    void openAsNew(const Automaton &automaton, AutomatonType type);

    AutomatonDocument m_document;
    SimulationPlayer *m_player;
    QTimer *m_saveTimer;
    bool m_unsaved = false;
    int m_sidePage = DefinitionPage;
    bool m_simulationVisible = false;
    int m_zoom = 100;
    QString m_language;

    QWidget *m_root = nullptr; ///< everything below is rebuilt when the language changes
    QList<std::pair<QToolButton *, QString>> m_wideTools; ///< tools with a text in wide windows
    QList<QToolButton *> m_sideButtons;
    QToolButton *m_transitionButton;
    QToolButton *m_undoButton;
    QToolButton *m_redoButton;
    QToolButton *m_simulationButton;
    QWidget *m_side;
    DefinitionPanel *m_definition;
    AlphabetPanel *m_alphabets;
    CanvasView *m_view;
    ZoomBar *m_zoomBar;
    SimulationPanel *m_simulationPanel;
    QWidget *m_tracePanel;
    QLabel *m_traceTitle;
    TapeView *m_tape;
    StackView *m_stack;
    QLabel *m_hint;
    QTimer *m_hintTimer;
    QPointer<StatePopup> m_statePopup;
    QPointer<TransitionPopup> m_transitionPopup;
};

} // namespace flaci::automata
