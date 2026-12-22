// Editable automaton: all operations of the editor, undo history and alphabets; independent of widgets.
#pragma once
#include "geometry.h"
#include "simulation.h"

#include <QObject>
#include <optional>

namespace flaci::automata {

/// The predefined alphabets offered in the editor.
const QList<QStringList> &inputAlphabets();
const QList<QStringList> &stackAlphabets(); ///< also used as output and tape alphabets

class AutomatonDocument : public QObject {
    Q_OBJECT
public:
    enum class Change {
        Position, ///< only coordinates
        Input,    ///< input word, last inputs or known results
        Content,  ///< states, transitions or alphabets
        Replaced, ///< a different automaton; references to states and transitions are invalid
    };
    Q_ENUM(Change)

    /// Throws Error if the content is damaged. An empty object creates the initial automaton.
    AutomatonDocument(const QString &json, AutomatonType type, QObject *parent = nullptr);

    const Automaton &automaton() const { return m_automaton; }
    AutomatonType type() const { return m_type; }
    const AutomatonGeometry &geometry() const { return m_geometry; }
    const CheckResult &check() const { return m_check; }
    QString toJson() const { return m_automaton.toJsonString(); }

    // --- states and transitions ---
    /// Adds a state at the point or near the centre of the automaton; returns its id.
    int addState(const std::optional<QPointF> &point = {});
    /// Adds a state at the point and a transition leading there.
    int addStateWithTransition(int source, const QPointF &point);
    TransitionRef addTransition(int source, int target);
    void removeState(int id);
    void removeTransition(const TransitionRef &ref);
    void renameState(int id, const QString &name); ///< changes the name if it is already used
    void setFinal(int id, bool final);
    void setStart(int id, bool start);
    void setOutput(int id, const QString &output);

    /// Dragging: changes the position without an undo step until finishMove().
    void moveState(int id, const QPointF &position);
    void bendTransition(const TransitionRef &ref, const QPointF &bend);
    void finishMove();

    // --- labels ---
    void toggleSymbol(const TransitionRef &ref, const QString &symbol);
    void setAllSymbols(const TransitionRef &ref, bool on);
    void addDefaultLabel(const TransitionRef &ref);
    void setLabel(const TransitionRef &ref, int index, const Label &label);
    void removeLabel(const TransitionRef &ref, int index); ///< may remove the transition as well
    /// Transition table: adds or removes source --symbol--> target; a DEA has only one target per symbol.
    void toggleTarget(int source, const QString &symbol, int target);
    QList<int> targets(int source, const QString &symbol) const;

    // --- alphabets ---
    void setAlphabet(const QStringList &alphabet);
    void setStackAlphabet(const QStringList &alphabet);
    static QStringList parseAlphabet(const QString &text); ///< comma separated symbols
    void setAllowPartial(bool on);

    // --- input ---
    void setInput(const QStringList &input);
    void appendInput(const QString &character); ///< matches the alphabet, ignoring the case if necessary
    void rememberInput();
    void removeLastInput(int index);
    void setAccepted(const QStringList &input, bool accepted);

    // --- whole automaton ---
    void replace(Automaton automaton);
    bool canUndo() const { return m_historyPosition > 0; }
    bool canRedo() const { return m_historyPosition < m_history.size() - 1; }
    void undo();
    void redo();

signals:
    void changed(flaci::automata::AutomatonDocument::Change change);

private:
    void adopt(Automaton automaton);
    void normaliseAlphabets();
    void removeInvalidLabels();
    void finishChange(Change change);
    void remember();
    void restore(qsizetype position);
    Transition *transition(const TransitionRef &ref);
    State &appendState(const std::optional<QPointF> &point);
    TransitionRef appendTransition(int source, int target);
    /// Label for an unused symbol of the state; `needed`: any symbol if all are used.
    std::optional<Label> defaultLabel(const State &state, bool needed) const;
    void moveStartAwayFrom(State &state);

    Automaton m_automaton;
    AutomatonType m_type;
    AutomatonGeometry m_geometry;
    CheckResult m_check;
    QStringList m_history; ///< JSON texts
    qsizetype m_historyPosition = -1;
};

} // namespace flaci::automata
