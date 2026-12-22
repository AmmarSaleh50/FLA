// Drawing area of a T-diagram: selecting and moving elements.
#pragma once
#include "diagram.h"

#include <QElapsedTimer>
#include <QHash>
#include <QPointF>
#include <QTimer>
#include <QWidget>

namespace flaci::gui {

class DiagramCanvas : public QWidget {
    Q_OBJECT
public:
    explicit DiagramCanvas(tdiag::Diagram &diagram, QWidget *parent = nullptr);

    void refresh(); ///< the diagram was modified
    void setViewportSize(const QSize &size);
    void highlight(const QList<int> &elements);

    static double snapped(double value); ///< to the 10 px raster used while dragging

signals:
    void selectionChanged();
    void elementsMoved(); ///< a drag operation has ended

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    int elementAt(const QPointF &position) const;

    tdiag::Diagram &m_diagram;
    QSize m_viewport;
    int m_pressed = 0;
    bool m_selectedByPress = false;
    bool m_dragged = false;
    QPointF m_pressPosition;
    QHash<int, QPointF> m_startPositions;
    QHash<int, QElapsedTimer> m_highlights;
    QTimer m_animation;
};

} // namespace flaci::gui
