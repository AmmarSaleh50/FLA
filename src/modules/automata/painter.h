// Draws automata: canvas, previews of the cards and exported pictures.
#pragma once
#include "geometry.h"
#include "simulation.h"

#include <QColor>
#include <QFont>
#include <QImage>

class QPainter;
class QPainterPath;

namespace flaci::automata {

/// Marked parts of the automaton; 0 and invalid references mark nothing.
struct Highlight {
    int selectedState = 0;
    int hoveredState = 0;
    int hoveredRing = 0;
    int playingState = 0;
    TransitionRef selectedTransition;
    TransitionRef hoveredTransition;
    bool hoveredLabel = false; ///< the pointer is over the label of the hovered transition
    TransitionRef playingTransition;
    int playingLabel = -1;
};

inline constexpr double RingOffset = 5; ///< the ring for new transitions around a state
inline constexpr double RingWidth = 16;
inline constexpr double HaloWidth = 15; ///< sensitive area of a transition

QFont canvasFont(double scale = 1);
/// Text centred vertically around y; x is the left end, centre or right end depending on the alignment.
void drawText(QPainter &painter, const QPointF &position, const QString &text,
              Qt::Alignment align = Qt::AlignHCenter);
/// Circle with name and output as used on the canvas and in the trace.
void paintState(QPainter &painter, const State &state, AutomatonType type, const QPointF &centre, double radius,
                double innerRadius, const QColor &fill);
QString limitText(const QString &text, int length = 5);

QPainterPath transitionPath(const State &source, const State &target, const TransitionGeometry &geometry);
QRectF labelRect(const Transition &transition, const TransitionGeometry &geometry);
QRectF contentBounds(const Automaton &automaton, const AutomatonGeometry &geometry);

/// Without `check` and highlights the plain picture is drawn.
void paintAutomaton(QPainter &painter, const Automaton &automaton, AutomatonType type,
                    const AutomatonGeometry &geometry, const Highlight &highlight = {},
                    const CheckResult *check = nullptr);
/// Line and arrow head following the pointer while a transition is created.
void paintNewTransition(QPainter &painter, const QPointF &from, const QPointF &to);

QImage renderImage(const Automaton &automaton, AutomatonType type, double scale);
QByteArray renderSvg(const Automaton &automaton, AutomatonType type, const QString &title);
QPixmap renderThumbnail(const Automaton &automaton, AutomatonType type, const QSize &size, qreal devicePixelRatio);

} // namespace flaci::automata
