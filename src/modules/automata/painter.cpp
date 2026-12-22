#include "painter.h"
#include "gui/chalk.h"
#include "gui/theme.h"

#include <QBuffer>
#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QScopedValueRollback>
#include <QSvgGenerator>
#include <cmath>
#include <numbers>
#include <ranges>

namespace flaci::automata {

namespace {

using namespace flaci::gui;

const QColor PlayHalo(255, 215, 64, 128);
const QColor PlayShadow(255, 215, 64, 204);
constexpr double LineHeight = 1.2; ///< of labels, relative to the font size
constexpr double ExportMargin = 10;
bool writingSvg = false; ///< the text in such a file is drawn with the fonts of the reader

QPen strokePen(const QColor &colour = color::Stroke()) { return QPen(colour, 2.2); }
QPen haloPen(const QColor &colour, double width) { return QPen(colour, width, Qt::SolidLine, Qt::FlatCap); }

void drawArrow(QPainter &painter, const QPolygonF &points, const QColor &colour)
{
    painter.setPen(Qt::NoPen);
    painter.setBrush(colour);
    painter.drawPolygon(points);
}

/// A piece of a label with its position; plain labels are written in one line, all others below each other.
struct LabelPart {
    QPointF position; ///< left end, vertical centre
    QString text;
    double width;
};

QList<LabelPart> layoutLabels(const Transition &transition, const TransitionGeometry &geometry)
{
    const QFontMetricsF metrics(canvasFont());
    const auto left = [&](double width) {
        if (geometry.textAlign & Qt::AlignLeft)
            return geometry.text.x();
        return geometry.text.x() - (geometry.textAlign & Qt::AlignRight ? width : width / 2);
    };
    const qsizetype count = transition.labels.size();
    QList<LabelPart> parts;
    if (count == 0)
        return parts;
    if (transition.labels.first().shape == Label::Plain) {
        double total = 0;
        for (qsizetype i = 0; i < count; ++i) {
            const QString text = transition.labels[i].display() + (i + 1 < count ? QStringLiteral(", ") : QString());
            parts.append({{total, geometry.text.y()}, text, metrics.horizontalAdvance(text)});
            total += parts.last().width;
        }
        for (LabelPart &part : parts)
            part.position.rx() += left(total);
        return parts;
    }
    const double line = LineHeight * canvasFont().pixelSize();
    const bool upwards = geometry.textAlign & Qt::AlignBottom;
    const double first = geometry.textAlign & Qt::AlignVCenter ? -double(count - 1) / 2 * line : 0;
    for (qsizetype i = 0; i < count; ++i) {
        const QString text = transition.labels[i].display();
        const double width = metrics.horizontalAdvance(text);
        parts.append({{left(width), geometry.text.y() + first + (upwards ? -line : line) * double(i)}, text, width});
    }
    return parts;
}

void drawShadow(QPainter &painter, const LabelPart &part, const QColor &colour)
{
    painter.setPen(colour);
    for (const QPointF &offset : {QPointF(-2, -2), QPointF(2, -2), QPointF(-2, 2), QPointF(2, 2)})
        drawText(painter, part.position + offset, part.text, Qt::AlignLeft);
}

void paintStart(QPainter &painter, const State &state)
{
    const double left = state.x - state.radius * 3;
    painter.setPen(strokePen());
    painter.drawLine(QPointF(state.x - state.radius, state.y), QPointF(left, state.y));
    painter.setFont(canvasFont(0.8));
    painter.setPen(color::Strong());
    painter.drawText(QPointF(left, state.y - 10), QStringLiteral("Start"));
    const double tip = state.x - state.radius;
    drawArrow(painter, {{tip, state.y}, {tip - 15, state.y - 7.5}, {tip - 15, state.y + 7.5}}, color::Stroke());
}

} // namespace

QFont canvasFont(double scale)
{
    QFont font;
    const int size = int(std::lround(16 * scale));
    if (!writingSvg)
        return bodyFont(size);
    font.setFamilies({QStringLiteral("Roboto"), QStringLiteral("Segoe UI"), QStringLiteral("Helvetica Neue")});
    font.setStyleHint(QFont::SansSerif);
    font.setPixelSize(size);
    return font;
}

QString limitText(const QString &text, int length)
{
    return text.size() > length ? text.left(length) + QStringLiteral("...") : text;
}

void drawText(QPainter &painter, const QPointF &position, const QString &text, Qt::Alignment align)
{
    const QFontMetricsF metrics(painter.font());
    double x = position.x();
    if (!(align & Qt::AlignLeft))
        x -= metrics.horizontalAdvance(text) / (align & Qt::AlignRight ? 1 : 2);
    painter.drawText(QPointF(x, position.y() + (metrics.ascent() - metrics.descent()) / 2), text);
}

void paintState(QPainter &painter, const State &state, AutomatonType type, const QPointF &centre, double radius,
                double innerRadius, const QColor &fill)
{
    painter.setPen(strokePen());
    painter.setBrush(fill);
    painter.drawEllipse(centre, radius, radius);
    if (state.final) {
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(centre, innerRadius, innerRadius);
    }
    if (type != AutomatonType::MOORE) {
        painter.setFont(canvasFont());
        drawText(painter, centre, limitText(state.name));
        return;
    }
    const double offset = radius * 0.4;
    painter.drawLine(centre - QPointF(radius * 0.7, 0), centre + QPointF(radius * 0.7, 0));
    painter.setFont(canvasFont(0.8));
    drawText(painter, centre - QPointF(0, offset), limitText(state.name));
    drawText(painter, centre + QPointF(0, offset), limitText(state.output));
}

QPainterPath transitionPath(const State &source, const State &target, const TransitionGeometry &geometry)
{
    QPainterPath path(QPointF(source.x, source.y));
    path.cubicTo(geometry.control[0], geometry.control[1], QPointF(target.x, target.y));
    return path;
}

QRectF labelRect(const Transition &transition, const TransitionGeometry &geometry)
{
    const double height = QFontMetricsF(canvasFont()).height();
    QRectF rect;
    for (const LabelPart &part : layoutLabels(transition, geometry))
        rect |= QRectF(part.position.x(), part.position.y() - height / 2, part.width, height);
    return rect;
}

QRectF contentBounds(const Automaton &automaton, const AutomatonGeometry &geometry)
{
    QRectF bounds;
    for (const auto [s, state] : std::views::enumerate(automaton.states)) {
        const double r = state.radius + 1;
        bounds |= QRectF(state.x - r, state.y - r, 2 * r, 2 * r);
        if (state.start)
            bounds |= QRectF(state.x - state.radius * 3, state.y - 24, state.radius * 3, 32);
        for (const auto [t, transition] : std::views::enumerate(state.transitions)) {
            if (const State *target = automaton.stateById(transition.target))
                bounds |= transitionPath(state, *target, geometry[s][t]).boundingRect().adjusted(-8, -8, 8, 8);
            bounds |= labelRect(transition, geometry[s][t]);
        }
    }
    return bounds;
}

void paintAutomaton(QPainter &painter, const Automaton &automaton, AutomatonType type,
                    const AutomatonGeometry &geometry, const Highlight &highlight, const CheckResult *check)
{
    painter.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
    for (const auto [s, state] : std::views::enumerate(std::as_const(automaton.states))) {
        if (state.start)
            paintStart(painter, state);
        for (const auto [t, transition] : std::views::enumerate(std::as_const(state.transitions))) {
            const State *target = automaton.stateById(transition.target);
            if (!target)
                continue;
            const TransitionGeometry &g = geometry[s][t];
            const TransitionRef ref{state.id, int(t)};
            const QPainterPath path = transitionPath(state, *target, g);
            painter.setBrush(Qt::NoBrush);
            painter.setPen(strokePen());
            painter.drawPath(path);
            const bool active =
                ref == highlight.selectedTransition || (ref == highlight.hoveredTransition && !highlight.hoveredLabel);
            QColor halo;
            if (ref == highlight.playingTransition)
                halo = PlayHalo;
            else if (check && check->states[s].transitions[t].error)
                halo = color::ErrorHighlight();
            else if (active)
                halo = color::Selection();
            if (halo.isValid()) {
                painter.setPen(haloPen(halo, HaloWidth));
                painter.drawPath(path);
            }
            drawArrow(painter, {g.arrow[0], g.arrow[2], g.arrow[3]}, active ? color::NewTransition() : color::Stroke());
        }
    }

    for (const auto [s, state] : std::views::enumerate(std::as_const(automaton.states))) {
        const QPointF centre(state.x, state.y);
        const bool playing = state.id == highlight.playingState;
        QColor halo;
        if (playing)
            halo = PlayHalo;
        else if (check && check->states[s].error)
            halo = color::ErrorHighlight();
        else if (state.id == highlight.selectedState || state.id == highlight.hoveredState)
            halo = color::Selection();
        painter.setBrush(Qt::NoBrush);
        if (halo.isValid()) {
            painter.setPen(haloPen(halo, 10));
            painter.drawEllipse(centre, state.radius, state.radius);
        }
        const QColor fill = playing                           ? color::Play()
            : state.id == highlight.selectedState ? color::SelectedState()
                                                  : color::SurfaceRaised();
        paintState(painter, state, type, centre, state.radius, state.radius * 0.8, fill);
        if (state.id == highlight.hoveredRing) {
            painter.setBrush(Qt::NoBrush);
            painter.setPen(haloPen(color::Selection(), RingWidth));
            painter.drawEllipse(centre, state.radius + RingOffset, state.radius + RingOffset);
        }
    }

    painter.setFont(canvasFont());
    for (const auto [s, state] : std::views::enumerate(std::as_const(automaton.states))) {
        for (const auto [t, transition] : std::views::enumerate(std::as_const(state.transitions))) {
            const TransitionRef ref{state.id, int(t)};
            const QList<LabelPart> parts = layoutLabels(transition, geometry[s][t]);
            for (const auto [i, part] : std::views::enumerate(parts)) {
                if (ref == highlight.playingTransition && i == highlight.playingLabel)
                    drawShadow(painter, part, PlayShadow);
                else if (check && check->states[s].transitions[t].labels.contains(i))
                    drawShadow(painter, part, color::ErrorHighlight());
                else if (ref == highlight.hoveredTransition && highlight.hoveredLabel)
                    drawShadow(painter, part, color::Selection());
                painter.setPen(color::Stroke());
                drawText(painter, part.position, part.text, Qt::AlignLeft);
            }
        }
    }
}

void paintNewTransition(QPainter &painter, const QPointF &from, const QPointF &to)
{
    painter.setPen(strokePen(color::NewTransition()));
    painter.drawLine(from, to);
    if (from == to)
        return;
    const double a = angle(from, to);
    const QPointF base = to - 10 * QPointF(std::cos(a), std::sin(a));
    const QPointF side = 7.5 * QPointF(std::cos(a - std::numbers::pi / 2), std::sin(a - std::numbers::pi / 2));
    drawArrow(painter, {to, base + side, base - side}, color::NewTransition());
}

QImage renderImage(const Automaton &automaton, AutomatonType type, double scale)
{
    const LightColors light;
    const AutomatonGeometry geometry = automatonGeometry(automaton);
    const QRectF bounds =
        contentBounds(automaton, geometry).adjusted(-ExportMargin, -ExportMargin, ExportMargin, ExportMargin);
    QImage image((bounds.size() * scale).toSize(), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.scale(scale, scale);
    painter.translate(-bounds.topLeft());
    paintAutomaton(painter, automaton, type, geometry);
    return image;
}

QByteArray renderSvg(const Automaton &automaton, AutomatonType type, const QString &title)
{
    const LightColors light;
    const QScopedValueRollback svg(writingSvg, true);
    const AutomatonGeometry geometry = automatonGeometry(automaton);
    const QRect bounds = contentBounds(automaton, geometry)
                             .adjusted(-ExportMargin, -ExportMargin, ExportMargin, ExportMargin)
                             .toAlignedRect();
    QByteArray data;
    QBuffer buffer(&data);
    buffer.open(QIODevice::WriteOnly);
    QSvgGenerator generator;
    generator.setOutputDevice(&buffer);
    generator.setTitle(title);
    generator.setResolution(96);
    generator.setSize(bounds.size());
    generator.setViewBox(QRect(QPoint(), bounds.size()));
    QPainter painter(&generator);
    painter.translate(-bounds.topLeft());
    paintAutomaton(painter, automaton, type, geometry);
    painter.end();
    return data;
}

QPixmap renderThumbnail(const Automaton &automaton, AutomatonType type, const QSize &size, qreal devicePixelRatio)
{
    QPixmap pixmap(size * devicePixelRatio);
    pixmap.setDevicePixelRatio(devicePixelRatio);
    pixmap.fill(color::Background());
    QPainter painter(&pixmap);
    paintGrid(painter, QRectF(QPointF(), size), 12);
    if (automaton.states.isEmpty())
        return pixmap;
    const auto [left, right] = std::minmax_element(automaton.states.cbegin(), automaton.states.cend(),
                                                   [](const State &a, const State &b) { return a.x < b.x; });
    const auto [top, bottom] = std::minmax_element(automaton.states.cbegin(), automaton.states.cend(),
                                                   [](const State &a, const State &b) { return a.y < b.y; });
    const QPointF centre((left->x + right->x) / 2, (top->y + bottom->y) / 2);
    const AutomatonGeometry geometry = automatonGeometry(automaton);
    painter.scale(0.4, 0.4);
    painter.translate(-centre * 0.75 + QPointF(264, 170));
    paintAutomaton(painter, automaton, type, geometry);
    return pixmap;
}

} // namespace flaci::automata
