// Makes a RuleDiagram read only: alternatives can be selected, but no controls are shown.
#pragma once
#include "gui/rulediagram.h"

namespace flaci::gui {

class ReadOnlyDiagram : public QObject {
public:
    explicit ReadOnlyDiagram(RuleDiagram *diagram);

protected:
    bool eventFilter(QObject *object, QEvent *event) override;

private:
    RuleSelection itemAt(const QPointF &position) const;
    void paint(QWidget *widget) const;

    RuleDiagram *m_diagram;
};

} // namespace flaci::gui
