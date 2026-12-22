#include "readonlydiagram.h"
#include "gui/theme.h"

#include <QMouseEvent>
#include <QPainter>

namespace flaci::gui {

ReadOnlyDiagram::ReadOnlyDiagram(RuleDiagram *diagram) : QObject(diagram), m_diagram(diagram)
{
    diagram->widget()->installEventFilter(this);
}

bool ReadOnlyDiagram::eventFilter(QObject *object, QEvent *event)
{
    switch (event->type()) {
    case QEvent::Paint: paint(static_cast<QWidget *>(object)); return true;
    case QEvent::MouseButtonPress:
        m_diagram->setSelection(itemAt(static_cast<QMouseEvent *>(event)->position()));
        m_diagram->widget()->setFocus();
        return true;
    case QEvent::MouseButtonRelease:
    case QEvent::MouseButtonDblClick:
    case QEvent::MouseMove: return true;
    case QEvent::KeyPress: event->ignore(); return true;
    default: return QObject::eventFilter(object, event);
    }
}

RuleSelection ReadOnlyDiagram::itemAt(const QPointF &position) const
{
    const QList<Rule> &rules = m_diagram->rules();
    for (int r = 0; r < rules.size(); ++r) {
        if (!m_diagram->rectOf({r}).contains(position))
            continue;
        for (int a = 0; a < rules[r].alternatives.size(); ++a) {
            if (!m_diagram->rectOf({r, a}).contains(position))
                continue;
            for (int e = 0; e < rules[r].alternatives[a].symbols.size(); ++e)
                if (m_diagram->rectOf({r, a, e}).contains(position))
                    return {r, a, e};
            return {r, a};
        }
        return {r};
    }
    return {};
}

void ReadOnlyDiagram::paint(QWidget *widget) const
{
    QPainter painter(widget);
    painter.fillRect(widget->rect(), color::Background);
    painter.save();
    RuleDiagram::paintRules(painter, m_diagram->rules());
    painter.restore();
    const RuleSelection selection = m_diagram->selection();
    painter.setPen(Qt::red);
    if (selection.rule >= 0)
        painter.drawRect(m_diagram->rectOf({selection.rule}).adjusted(0, 0, -1, -1));
    if (selection.alternative >= 0)
        painter.fillRect(m_diagram->rectOf({selection.rule, selection.alternative}), QColor(255, 255, 255, 60));
    if (selection.element >= 0)
        painter.drawRoundedRect(m_diagram->rectOf(selection).adjusted(0.5, 0.5, -0.5, -0.5), 3, 3);
}

} // namespace flaci::gui
