// Left panel: definition of the automaton type and choice of the alphabets.
#pragma once
#include "automatondocument.h"

#include <QScrollArea>

class QCheckBox;
class QLabel;

namespace flaci::automata {

class DefinitionPanel : public QScrollArea {
    Q_OBJECT
public:
    explicit DefinitionPanel(AutomatonDocument *document, QWidget *parent = nullptr);
    void setDescription(const QString &text);

signals:
    void allowPartialChanged();

private:
    QWidget *m_descriptionRow;
    QLabel *m_description;
    QCheckBox *m_allowPartial = nullptr;
};

class AlphabetPanel : public QScrollArea {
    Q_OBJECT
public:
    explicit AlphabetPanel(AutomatonDocument *document, QWidget *parent = nullptr);
    void applyPending(); ///< takes over an alphabet that is still being typed

private:
    class Section;
    QList<Section *> m_sections;
};

} // namespace flaci::automata
