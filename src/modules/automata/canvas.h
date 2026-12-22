// Drawing area for states and transitions with all mouse interactions.
#pragma once
#include "automatondocument.h"
#include "painter.h"

#include <QScrollArea>

namespace flaci::automata {

/// The drawing itself; its size depends on content and zoom.
class Canvas : public QWidget {
    Q_OBJECT
public:
    Canvas(AutomatonDocument *document, QWidget *parent = nullptr);

    int zoom() const { return m_zoom; }
    void setZoom(int percent);
    /// Next click selects the source, the following one the target of a new transition.
    void setTransitionMode(bool on);
    bool transitionMode() const { return m_transitionMode; }
    void select(int state, const TransitionRef &transition = {});
    void clearSelection() { select(0); }
    int selectedState() const { return m_highlight.selectedState; }
    TransitionRef selectedTransition() const { return m_highlight.selectedTransition; }
    void setPlaying(int state, const TransitionRef &transition, int label);
    QPoint toWidget(const QPointF &point) const; ///< automaton coordinates to widget coordinates
    void updateExtent();                         ///< adapts the size to content and view

signals:
    void stateClicked(int id, const QPoint &globalPosition);
    void transitionClicked(const flaci::automata::TransitionRef &ref, const QPoint &globalPosition);
    void backgroundPressed();
    void transitionModeChanged(bool on);
    void hint(const QString &text);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    enum class Drag { None, State, Transition, NewTransition };
    struct Hit {
        int state = 0;
        bool ring = false;
        TransitionRef transition;
        bool label = false;
    };
    Hit hitTest(const QPointF &point) const;
    QPointF toDocument(const QPointF &widgetPosition) const;
    void hover(const Hit &hit);
    void startNewTransition(int source, const QPointF &point);
    void moveNewTransition(const QPointF &point);
    void finishNewTransition();
    void cancelNewTransition();
    void bend(const QPointF &point);

    AutomatonDocument *m_document;
    Highlight m_highlight;
    int m_zoom = 100;
    QPointF m_origin; ///< automaton coordinates of the top left corner

    Drag m_drag = Drag::None;
    int m_dragState = 0;
    TransitionRef m_dragTransition;
    QPointF m_dragStart;     ///< pointer position in automaton coordinates
    QPointF m_dragItemStart; ///< state position or bend
    bool m_moved = false;

    bool m_transitionMode = false;
    int m_newSource = 0;           ///< source of the transition being created
    int m_newTarget = 0;           ///< state under the pointer
    QPointF m_newEnd;
    bool m_createsState = false;   ///< releasing here creates the target state as well
};

/// Scrollable canvas.
class CanvasView : public QScrollArea {
public:
    explicit CanvasView(AutomatonDocument *document, QWidget *parent = nullptr);
    Canvas *canvas() const { return m_canvas; }

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    Canvas *m_canvas;
};

/// Six bars of different heights that select the zoom.
class ZoomBar : public QWidget {
    Q_OBJECT
public:
    explicit ZoomBar(QWidget *parent = nullptr);
    void setZoom(int percent);

signals:
    void selected(int percent);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

private:
    int m_zoom = 100;
};

} // namespace flaci::automata
