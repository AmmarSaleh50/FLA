// Editable transition table of finite automata.
#pragma once
#include "automatondocument.h"

#include <QDialog>

class QScrollArea;

namespace flaci::automata {

class DeltaTable : public QDialog {
    Q_OBJECT
public:
    explicit DeltaTable(AutomatonDocument *document, QWidget *parent = nullptr);
    const QList<int> &newStates() const { return m_newStates; } ///< added here, not placed yet
    QString toHtml() const;

private:
    void rebuild();
    void copy() const;
    QString cellText(int state, const QString &symbol) const;
    QStringList symbols() const; ///< columns, "" is epsilon

    AutomatonDocument *m_document;
    QWidget *m_table = nullptr;
    QScrollArea *m_area;
    QList<int> m_newStates;
};

} // namespace flaci::automata
