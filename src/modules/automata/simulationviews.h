// Results of a simulation: list of configurations, tape, stack and output.
#pragma once
#include "simulationplayer.h"

#include <QAbstractScrollArea>
#include <QWidget>

class QLabel;

namespace flaci::automata {

/// All machines with their configurations; a click plays from there.
class TraceView : public QAbstractScrollArea {
    Q_OBJECT
public:
    TraceView(const AutomatonDocument *document, SimulationPlayer *player, QWidget *parent = nullptr);

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    struct Row {
        int top = 0;
        int height = 0;
        QList<int> lefts; ///< left edge of every configuration and the right edge of the last one
    };
    struct Hit {
        int trace = -1;
        int step = -1; ///< -1: button of the machine
    };
    void rebuild();
    void updateScrollBars();
    void paintConfiguration(QPainter &painter, const Trace &trace, int step, const QRect &rect, bool current) const;
    int textWidth(const Configuration &configuration) const;
    Hit hitTest(const QPoint &position) const;

    const AutomatonDocument *m_document;
    SimulationPlayer *m_player;
    QList<Row> m_rows;
    QSize m_extent;
};

/// Panel over the canvas with the tape of a Turing machine.
class TapeView : public QWidget {
public:
    TapeView(SimulationPlayer *player, QWidget *parent = nullptr);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    const SimulationPlayer *m_player;
};

/// Panel over the canvas with the stack or the output; can be collapsed.
class StackView : public QWidget {
public:
    StackView(const AutomatonDocument *document, SimulationPlayer *player, QWidget *parent = nullptr);
    void setMaximumPanelHeight(int height);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

private:
    QString title() const;
    QStringList symbols() const;
    void updateSize();
    const SimulationPlayer *m_player;
    bool m_isOutput;
    bool m_collapsed = false;
    int m_maximumHeight = 1000;
};

} // namespace flaci::automata
