#include "chalk.h"
#include "theme.h"

#include <QHash>
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QRandomGenerator>
#include <cmath>
#include <numbers>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace flaci::gui {

namespace {

constexpr double PointDistance = 4;
constexpr int GrainSize = 128;

/// Mostly opaque with small gaps, like chalk on a rough board.
QBrush grain(const QColor &color)
{
    static QHash<QRgb, QBrush> brushes;
    QBrush &brush = brushes[color.rgba()];
    if (brush.style() == Qt::NoBrush) {
        QRandomGenerator random(7);
        QImage image(GrainSize, GrainSize, QImage::Format_ARGB32);
        for (int y = 0; y < GrainSize; ++y) {
            for (int x = 0; x < GrainSize; ++x) {
                QColor pixel = color;
                pixel.setAlphaF(color.alphaF() * (random.bounded(100) < 16 ? 0.35f : 0.8f + 0.2f * float(random.generateDouble())));
                image.setPixelColor(x, y, pixel);
            }
        }
        brush = QBrush(image);
    }
    return brush;
}

} // namespace

QPolygonF handDrawn(const QPainterPath &path, uint seed, double wobble)
{
    QRandomGenerator random(seed);
    const double phase1 = random.generateDouble() * 2 * std::numbers::pi;
    const double phase2 = random.generateDouble() * 2 * std::numbers::pi;
    const double length = path.length();
    if (!themeLook().handDrawn)
        wobble = 0;
    const int count = std::max(2, int(length / PointDistance));
    QPolygonF points;
    points.reserve(count + 1);
    for (int i = 0; i <= count; ++i) {
        const double t = double(i) / count;
        const double angle = path.angleAtPercent(t) * std::numbers::pi / 180;
        const double s = t * length;
        const double offset = wobble * (0.65 * std::sin(s / 41 + phase1) + 0.35 * std::sin(s / 13 + phase2));
        points.append(path.pointAtPercent(t) + offset * QPointF(std::sin(angle), std::cos(angle)));
    }
    return points;
}

QPen chalkPen(const QColor &color, double width)
{
    return QPen(isDarkTheme() && themeLook().handDrawn ? grain(color) : QBrush(color), width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
}

void paintGrid(QPainter &painter, const QRectF &area, double step)
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    const double left = std::ceil(area.left() / step) * step, top = std::ceil(area.top() / step) * step;
    const QColor gridColor = color::Grid();
    switch (themeLook().pattern) {
    case ThemeLook::Pattern::Dots: {
        painter.setPen(QPen(gridColor, 2, Qt::SolidLine, Qt::RoundCap));
        QPolygonF dots;
        for (double y = top; y <= area.bottom(); y += step)
            for (double x = left; x <= area.right(); x += step)
                dots.append({x, y});
        painter.drawPoints(dots);
        break;
    }
    case ThemeLook::Pattern::Lines: { // every fifth one is stronger
        QColor weak = gridColor;
        weak.setAlphaF(gridColor.alphaF() * 0.5f);
        QList<QLineF> lines[2];
        for (double y = top; y <= area.bottom(); y += step)
            lines[std::lround(y / step) % 5 == 0].append({area.left(), y, area.right(), y});
        for (double x = left; x <= area.right(); x += step)
            lines[std::lround(x / step) % 5 == 0].append({x, area.top(), x, area.bottom()});
        painter.setRenderHint(QPainter::Antialiasing, false);
        painter.setPen(QPen(weak, 0));
        painter.drawLines(lines[0]);
        painter.setPen(QPen(gridColor, 0));
        painter.drawLines(lines[1]);
        break;
    }
    case ThemeLook::Pattern::Crosses: {
        QList<QLineF> crosses;
        for (double y = std::ceil(area.top() / (2 * step)) * 2 * step; y <= area.bottom() + step; y += 2 * step) {
            for (double x = std::ceil(area.left() / (2 * step)) * 2 * step; x <= area.right() + step; x += 2 * step) {
                crosses.append({x - 3, y, x + 3, y});
                crosses.append({x, y - 3, x, y + 3});
            }
        }
        painter.setPen(QPen(gridColor, 1.5));
        painter.drawLines(crosses);
        break;
    }
    case ThemeLook::Pattern::None: break;
    }
    painter.restore();
}

void drawHandDrawn(QPainter &painter, const QPolygonF &line, double progress)
{
    const int count = int(std::lround(double(line.size()) * std::clamp(progress, 0.0, 1.0)));
    if (count > 1)
        painter.drawPolyline(line.constData(), count);
}

bool animationsEnabled()
{
#ifdef Q_OS_WIN
    BOOL enabled = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &enabled, 0);
    return enabled;
#else
    return true;
#endif
}

} // namespace flaci::gui
