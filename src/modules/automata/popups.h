// Small panels next to the selected state or transition.
#pragma once
#include "automatondocument.h"

#include <QFrame>

class QCheckBox;
class QLineEdit;
class QTimer;
class QVBoxLayout;

namespace flaci::automata {

class Popup : public QFrame {
    Q_OBJECT
public:
    /// Shows the panel near the position (parent coordinates) without leaving the parent.
    void openAt(const QPoint &position);

protected:
    Popup(AutomatonDocument *document, QWidget *parent);
    void fitIntoParent();

    AutomatonDocument *m_document;
    QVBoxLayout *m_layout;
};

class StatePopup : public Popup {
    Q_OBJECT
public:
    StatePopup(AutomatonDocument *document, int state, QWidget *parent);
    int state() const { return m_state; }
    void applyPending(); ///< takes over text that is still being typed

private:
    void apply();
    void refresh();
    int m_state;
    QLineEdit *m_name;
    QLineEdit *m_output = nullptr;
    QCheckBox *m_final = nullptr;
    QCheckBox *m_start;
    QTimer *m_typing;
};

class TransitionPopup : public Popup {
    Q_OBJECT
public:
    TransitionPopup(AutomatonDocument *document, const TransitionRef &transition, QWidget *parent);
    const TransitionRef &transition() const { return m_transition; }
    int target() const { return m_target; } ///< state the transition led to when the popup was opened

private:
    void rebuild();
    void scheduleRebuild();
    QWidget *createSymbolButtons(const Transition &transition);
    QWidget *createLabelRow(int index, const Label &label);

    TransitionRef m_transition;
    int m_target;
    QWidget *m_content = nullptr;
    int m_scrollPosition = 0;
};

} // namespace flaci::automata
