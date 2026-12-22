// Building blocks that can be dragged into a T-diagram.
#pragma once
#include "diagram.h"

#include <QWidget>

namespace flaci::gui {

class ComponentPalette : public QWidget {
    Q_OBJECT
public:
    explicit ComponentPalette(QWidget *parent = nullptr);
    void retranslate();
    /// Position of a component, also used by the tests.
    static QRect componentRect(tdiag::ElementType type);

signals:
    /// `topLeft` is the global position of the new element.
    void dragMoved(flaci::tdiag::ElementType type, const QPoint &topLeft, const QSize &size);
    void dragFinished();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    bool event(QEvent *event) override;

private:
    std::optional<tdiag::ElementType> componentAt(const QPoint &position) const;
    std::optional<tdiag::ElementType> m_dragged;
    bool m_moving = false;
};

} // namespace flaci::gui
