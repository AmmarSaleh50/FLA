// Navigation: the modules are the cells of a Turing machine's tape, its head is at the current one.
#pragma once
#include "gui/module.h"

#include <QMap>
#include <QVariantAnimation>
#include <QWidget>

class QToolButton;

namespace flaci::gui {

class Tape : public QWidget {
    Q_OBJECT
public:
    explicit Tape(QWidget *parent = nullptr);
    void setCurrent(ModuleId module); ///< moves the head
    void retranslate();
    QToolButton *cell(ModuleId module) const { return m_cells[module]; }
    QSize minimumSizeHint() const override;

signals:
    void selected(flaci::gui::ModuleId module);

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    class Head;
    void layoutCells();

    QMap<ModuleId, QToolButton *> m_cells;
    Head *m_head;
    QVariantAnimation m_move;
    ModuleId m_current = ModuleId::Home;
    int m_end = 0; ///< right end of the last cell
};

} // namespace flaci::gui
