#include "canvas.h"

#include <QBuffer>
#include <QFontMetricsF>
#include <QJSEngine>
#include <QPainter>
#include <QRegularExpression>
#include <cmath>
#include <numbers>

namespace flaci::generator {

QColor cssColor(const QString &text)
{
    static const QRegularExpression function(
        QStringLiteral(R"(^\s*rgba?\(\s*([\d.+-]+)\s*,\s*([\d.+-]+)\s*,\s*([\d.+-]+)\s*(?:,\s*([\d.+-]+)\s*)?\)\s*$)"),
        QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch match = function.match(text);
    if (!match.hasMatch())
        return QColor::fromString(text.trimmed());
    const auto channel = [&match](int i) { return std::clamp(int(std::lround(match.captured(i).toDouble())), 0, 255); };
    QColor color(channel(1), channel(2), channel(3));
    if (!match.captured(4).isEmpty())
        color.setAlphaF(float(std::clamp(match.captured(4).toDouble(), 0.0, 1.0)));
    return color;
}

void CanvasGradient::addColorStop(double position, const QString &color)
{
    m_gradient.setColorAt(std::clamp(position, 0.0, 1.0), cssColor(color));
}

void CanvasContext::resize(int width, int height)
{
    m_image = QImage(std::clamp(width, 1, 8192), std::clamp(height, 1, 8192), QImage::Format_ARGB32_Premultiplied);
    m_image.fill(Qt::transparent);
    m_path = {};
    m_state = {};
    m_stack.clear();
}

void CanvasContext::setImage(const QImage &image)
{
    resize(image.width(), image.height());
    m_image = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

// --- pixels ---------------------------------------------------------------------------------------

QJSValue CanvasContext::getImageData(double x, double y, double width, double height)
{
    QJSEngine *engine = qjsEngine(this);
    const QRect area = QRectF(x, y, width, height).normalized().toRect();
    if (area.isEmpty() || qint64(area.width()) * area.height() > 64 * 1024 * 1024) {
        engine->throwError(QJSValue::RangeError, QStringLiteral("getImageData: invalid size"));
        return {};
    }
    const QImage part = m_image.copy(area).convertToFormat(QImage::Format_RGBA8888); // transparent outside
    QByteArray data;
    data.reserve(qsizetype(area.width()) * area.height() * 4);
    for (int row = 0; row < part.height(); ++row)
        data.append(reinterpret_cast<const char *>(part.constScanLine(row)), qsizetype(part.width()) * 4);
    return engine->globalObject().property(QStringLiteral("ImageData"))
        .callAsConstructor({engine->toScriptValue(data), area.width(), area.height()});
}

QJSValue CanvasContext::createImageData(const QJSValue &width, double height)
{
    const QJSValue other = width.property(QStringLiteral("width"));
    return qjsEngine(this)->globalObject().property(QStringLiteral("ImageData"))
        .callAsConstructor(other.isNumber()
                               ? QJSValueList{other, width.property(QStringLiteral("height"))}
                               : QJSValueList{std::floor(width.toNumber()), std::floor(height)});
}

void CanvasContext::putImageData(const QJSValue &data, double x, double y)
{
    const int width = data.property(QStringLiteral("width")).toInt();
    const int height = data.property(QStringLiteral("height")).toInt();
    const QByteArray bytes = qjsEngine(this)->fromScriptValue<QByteArray>(
        data.property(QStringLiteral("data")).property(QStringLiteral("buffer")));
    if (width < 1 || height < 1 || bytes.size() < qsizetype(width) * height * 4)
        return;
    QPainter painter(&m_image);
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    painter.drawImage(QPoint(int(x), int(y)), QImage(reinterpret_cast<const uchar *>(bytes.constData()), width, height,
                                                     qsizetype(width) * 4, QImage::Format_RGBA8888));
}

QImage CanvasContext::imageOf(const QJSValue &image) const
{
    const QJSValue function = image.property(QStringLiteral("getContext"));
    const QJSValue context = function.isCallable() ? function.callWithInstance(image, {QStringLiteral("2d")}) : image;
    const auto *source = qobject_cast<CanvasContext *>(context.toQObject());
    return source ? source->m_image : QImage();
}

void CanvasContext::drawImage(const QJSValue &image, double a, double b)
{
    const QImage picture = imageOf(image);
    drawImage(image, 0, 0, picture.width(), picture.height(), a, b, picture.width(), picture.height());
}

void CanvasContext::drawImage(const QJSValue &image, double a, double b, double c, double d)
{
    const QImage picture = imageOf(image);
    drawImage(image, 0, 0, picture.width(), picture.height(), a, b, c, d);
}

void CanvasContext::drawImage(const QJSValue &image, double sx, double sy, double sw, double sh, double x, double y,
                              double width, double height)
{
    const QImage picture = imageOf(image);
    if (picture.isNull())
        return;
    draw([&](QPainter &painter) {
        painter.setTransform(m_state.transform, true);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, m_state.smooth);
        painter.drawImage(QRectF(x, y, width, height), picture, QRectF(sx, sy, sw, sh));
    });
}

QObject *CanvasContext::createPattern(const QJSValue &image, const QString &repetition)
{
    QImage picture = imageOf(image);
    if (picture.isNull())
        return nullptr;
    if (!repetition.isEmpty() && repetition != QLatin1String("repeat")) {
        // the other directions are filled with transparent pixels
        QImage padded(repetition == QLatin1String("repeat-x") ? picture.width() : 8192,
                      repetition == QLatin1String("repeat-y") ? picture.height() : 8192,
                      QImage::Format_ARGB32_Premultiplied);
        padded.fill(Qt::transparent);
        QPainter(&padded).drawImage(0, 0, picture);
        picture = padded;
    }
    return new CanvasPattern(picture);
}

// --- state ----------------------------------------------------------------------------------------

static const QHash<QString, QPainter::CompositionMode> &compositionModes()
{
    static const QHash<QString, QPainter::CompositionMode> modes{
        {QStringLiteral("source-over"), QPainter::CompositionMode_SourceOver},
        {QStringLiteral("source-in"), QPainter::CompositionMode_SourceIn},
        {QStringLiteral("source-out"), QPainter::CompositionMode_SourceOut},
        {QStringLiteral("source-atop"), QPainter::CompositionMode_SourceAtop},
        {QStringLiteral("destination-over"), QPainter::CompositionMode_DestinationOver},
        {QStringLiteral("destination-in"), QPainter::CompositionMode_DestinationIn},
        {QStringLiteral("destination-out"), QPainter::CompositionMode_DestinationOut},
        {QStringLiteral("destination-atop"), QPainter::CompositionMode_DestinationAtop},
        {QStringLiteral("lighter"), QPainter::CompositionMode_Plus},
        {QStringLiteral("copy"), QPainter::CompositionMode_Source},
        {QStringLiteral("xor"), QPainter::CompositionMode_Xor},
        {QStringLiteral("multiply"), QPainter::CompositionMode_Multiply},
        {QStringLiteral("screen"), QPainter::CompositionMode_Screen},
        {QStringLiteral("overlay"), QPainter::CompositionMode_Overlay},
        {QStringLiteral("darken"), QPainter::CompositionMode_Darken},
        {QStringLiteral("lighten"), QPainter::CompositionMode_Lighten},
        {QStringLiteral("color-dodge"), QPainter::CompositionMode_ColorDodge},
        {QStringLiteral("color-burn"), QPainter::CompositionMode_ColorBurn},
        {QStringLiteral("hard-light"), QPainter::CompositionMode_HardLight},
        {QStringLiteral("soft-light"), QPainter::CompositionMode_SoftLight},
        {QStringLiteral("difference"), QPainter::CompositionMode_Difference},
        {QStringLiteral("exclusion"), QPainter::CompositionMode_Exclusion}};
    return modes;
}

void CanvasContext::setCompositeOperation(const QString &operation)
{
    if (compositionModes().contains(operation))
        m_state.compositeOperation = operation;
}

void CanvasContext::setShadowColor(const QString &color)
{
    if (cssColor(color).isValid())
        m_state.shadowColor = color;
}

void CanvasContext::setLineDash(const QJSValue &lengths)
{
    QList<double> dashes;
    const int count = lengths.property(QStringLiteral("length")).toInt();
    for (int i = 0; i < count; ++i) {
        const double length = lengths.property(quint32(i)).toNumber();
        if (!std::isfinite(length) || length < 0)
            return;
        dashes.append(length);
    }
    if (dashes.size() % 2 == 1)
        dashes += dashes;
    m_state.dashes = dashes;
}

QJSValue CanvasContext::getLineDash()
{
    QJSValue result = qjsEngine(this)->newArray(uint(m_state.dashes.size()));
    for (int i = 0; i < m_state.dashes.size(); ++i)
        result.setProperty(quint32(i), m_state.dashes[i]);
    return result;
}

QString CanvasContext::toDataURL() const
{
    QByteArray data;
    QBuffer buffer(&data);
    buffer.open(QIODevice::WriteOnly);
    m_image.save(&buffer, "PNG");
    return QStringLiteral("data:image/png;base64,") + QString::fromLatin1(data.toBase64());
}

void CanvasContext::restore()
{
    if (!m_stack.isEmpty())
        m_state = m_stack.takeLast();
}

void CanvasContext::transform(double a, double b, double c, double d, double e, double f)
{
    m_state.transform = QTransform(a, b, c, d, e, f) * m_state.transform;
}

void CanvasContext::setTransform(double a, double b, double c, double d, double e, double f)
{
    m_state.transform = QTransform(a, b, c, d, e, f);
}

// --- path -----------------------------------------------------------------------------------------

void CanvasContext::ensureSubpath(double x, double y)
{
    if (m_path.elementCount() == 0)
        moveTo(x, y);
}

void CanvasContext::lineTo(double x, double y)
{
    ensureSubpath(x, y);
    m_path.lineTo(map(x, y));
}

void CanvasContext::quadraticCurveTo(double cx, double cy, double x, double y)
{
    ensureSubpath(cx, cy);
    m_path.quadTo(map(cx, cy), map(x, y));
}

void CanvasContext::bezierCurveTo(double ax, double ay, double bx, double by, double x, double y)
{
    ensureSubpath(ax, ay);
    m_path.cubicTo(map(ax, ay), map(bx, by), map(x, y));
}

void CanvasContext::arcTo(double ax, double ay, double bx, double by, double radius)
{
    ensureSubpath(ax, ay);
    const QPointF corner(ax, ay);
    const QPointF from = m_state.transform.inverted().map(m_path.currentPosition()) - corner;
    const QPointF to = QPointF(bx, by) - corner;
    const double lengths = std::hypot(from.x(), from.y()) * std::hypot(to.x(), to.y());
    const double cross = from.x() * to.y() - from.y() * to.x();
    if (radius <= 0 || lengths == 0 || std::abs(cross) < 1e-9 * lengths) {
        lineTo(ax, ay);
        return;
    }
    const double half = std::acos(std::clamp(QPointF::dotProduct(from, to) / lengths, -1.0, 1.0)) / 2;
    const QPointF u = from / std::hypot(from.x(), from.y()), v = to / std::hypot(to.x(), to.y());
    const QPointF bisector = (u + v) / std::hypot(u.x() + v.x(), u.y() + v.y());
    const QPointF center = corner + bisector * (radius / std::sin(half));
    const double tangent = radius / std::tan(half);
    const QPointF start = corner + u * tangent - center, end = corner + v * tangent - center;
    arc(center.x(), center.y(), radius, std::atan2(start.y(), start.x()), std::atan2(end.y(), end.x()), cross > 0);
}

void CanvasContext::ellipse(double x, double y, double radiusX, double radiusY, double rotation, double start,
                            double end, bool counterclockwise)
{
    const QTransform saved = m_state.transform;
    m_state.transform.translate(x, y);
    m_state.transform.rotateRadians(rotation);
    m_state.transform.scale(radiusX, radiusY);
    arc(0, 0, 1, start, end, counterclockwise);
    m_state.transform = saved;
}

void CanvasContext::rect(double x, double y, double width, double height)
{
    m_path.addPolygon(m_state.transform.map(QPolygonF(QRectF(x, y, width, height))));
    m_path.closeSubpath();
    moveTo(x, y);
}

void CanvasContext::arc(double x, double y, double radius, double start, double end, bool counterclockwise)
{
    constexpr double Turn = 2 * std::numbers::pi;
    double sweep = end - start;
    if (counterclockwise ? sweep <= -Turn : sweep >= Turn) {
        sweep = counterclockwise ? -Turn : Turn;
    } else {
        sweep = std::fmod(sweep, Turn);
        if (counterclockwise && sweep > 0)
            sweep -= Turn;
        else if (!counterclockwise && sweep < 0)
            sweep += Turn;
    }
    const QRectF box(x - radius, y - radius, 2 * radius, 2 * radius);
    QPainterPath path; // angles of QPainterPath run counterclockwise
    path.arcMoveTo(box, -qRadiansToDegrees(start));
    path.arcTo(box, -qRadiansToDegrees(start), -qRadiansToDegrees(sweep));
    if (m_path.elementCount() == 0)
        m_path.addPath(m_state.transform.map(path));
    else
        m_path.connectPath(m_state.transform.map(path));
}

// --- drawing --------------------------------------------------------------------------------------

void CanvasContext::setStyle(const QJSValue &style, QJSValue &value, QBrush &brush)
{
    if (const auto *gradient = qobject_cast<CanvasGradient *>(style.toQObject())) {
        brush = gradient->gradient();
        value = style;
    } else if (const auto *pattern = qobject_cast<CanvasPattern *>(style.toQObject())) {
        brush = QBrush(pattern->image());
        value = style;
    } else if (const QColor color = cssColor(style.toString()); color.isValid()) {
        brush = color;
        value = style;
    }
}

void CanvasContext::prepare(QPainter &painter) const
{
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setOpacity(m_state.alpha);
    painter.setCompositionMode(compositionModes().value(m_state.compositeOperation));
    if (m_state.clipped)
        painter.setClipPath(m_state.clip);
}

/// Three box filters come close to a Gaussian one.
static void blur(QImage &image, double deviation)
{
    const int radius = int(std::lround(deviation * 0.94));
    if (radius < 1)
        return;
    std::vector<uchar> line;
    const auto pass = [&](uchar *start, int count, qsizetype step) {
        line.resize(size_t(count) * 4);
        for (int i = 0; i < count; ++i)
            std::copy_n(start + i * step, 4, line.begin() + i * 4);
        for (int channel = 0; channel < 4; ++channel) {
            const auto at = [&](int i) { return i < 0 || i >= count ? 0 : int(line[size_t(i) * 4 + size_t(channel)]); };
            int sum = 0;
            for (int i = -radius; i <= radius; ++i)
                sum += at(i);
            for (int i = 0; i < count; ++i) {
                start[i * step + channel] = uchar(sum / (2 * radius + 1));
                sum += at(i + radius + 1) - at(i - radius);
            }
        }
    };
    for (int repetition = 0; repetition < 3; ++repetition) {
        for (int y = 0; y < image.height(); ++y)
            pass(image.scanLine(y), image.width(), 4);
        for (int x = 0; x < image.width(); ++x)
            pass(image.bits() + x * 4, image.height(), image.bytesPerLine());
    }
}

void CanvasContext::draw(const std::function<void(QPainter &)> &action)
{
    const QColor shadow = cssColor(m_state.shadowColor);
    if (shadow.alpha() > 0 && (m_state.shadowBlur > 0 || m_state.shadowOffsetX != 0 || m_state.shadowOffsetY != 0)) {
        QImage layer(m_image.size(), QImage::Format_ARGB32_Premultiplied);
        layer.fill(Qt::transparent);
        {
            QPainter painter(&layer);
            painter.setRenderHint(QPainter::Antialiasing);
            painter.save();
            action(painter);
            painter.restore();
            painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
            painter.fillRect(layer.rect(), shadow);
        }
        blur(layer, m_state.shadowBlur / 2);
        QPainter painter(&m_image);
        prepare(painter);
        painter.drawImage(QPointF(m_state.shadowOffsetX, m_state.shadowOffsetY), layer);
    }
    QPainter painter(&m_image);
    prepare(painter);
    action(painter);
}

QPen CanvasContext::pen() const
{
    QPen pen(m_state.stroke, m_state.lineWidth);
    pen.setCapStyle(m_state.lineCap == QLatin1String("round")        ? Qt::RoundCap
                        : m_state.lineCap == QLatin1String("square") ? Qt::SquareCap
                                                                     : Qt::FlatCap);
    pen.setJoinStyle(m_state.lineJoin == QLatin1String("round")       ? Qt::RoundJoin
                         : m_state.lineJoin == QLatin1String("bevel") ? Qt::BevelJoin
                                                                      : Qt::SvgMiterJoin);
    pen.setMiterLimit(m_state.miterLimit);
    if (std::any_of(m_state.dashes.cbegin(), m_state.dashes.cend(), [](double length) { return length > 0; })) {
        QList<qreal> pattern; // in units of the line width
        for (const double length : m_state.dashes)
            pattern.append(length / m_state.lineWidth);
        pen.setDashPattern(pattern);
        pen.setDashOffset(m_state.dashOffset / m_state.lineWidth);
    }
    return pen;
}

void CanvasContext::fill()
{
    QPainterPath path = m_state.transform.inverted().map(m_path);
    path.setFillRule(Qt::WindingFill);
    draw([&](QPainter &painter) {
        painter.setTransform(m_state.transform, true);
        painter.fillPath(path, m_state.fill);
    });
}

void CanvasContext::strokePath(const QPainterPath &devicePath)
{
    draw([&](QPainter &painter) {
        painter.setTransform(m_state.transform, true);
        painter.strokePath(m_state.transform.inverted().map(devicePath), pen());
    });
}

void CanvasContext::stroke() { strokePath(m_path); }

void CanvasContext::clip()
{
    QPainterPath path = m_path;
    path.setFillRule(Qt::WindingFill);
    m_state.clip = m_state.clipped ? m_state.clip.intersected(path) : path;
    m_state.clipped = true;
}

void CanvasContext::clearRect(double x, double y, double width, double height)
{
    QPainter painter(&m_image);
    prepare(painter);
    painter.setOpacity(1);
    painter.setTransform(m_state.transform, true);
    painter.setCompositionMode(QPainter::CompositionMode_Clear);
    painter.fillRect(QRectF(x, y, width, height), Qt::transparent);
}

void CanvasContext::fillRect(double x, double y, double width, double height)
{
    draw([&](QPainter &painter) {
        painter.setTransform(m_state.transform, true);
        painter.fillRect(QRectF(x, y, width, height).normalized(), m_state.fill);
    });
}

void CanvasContext::strokeRect(double x, double y, double width, double height)
{
    QPainterPath path;
    path.addRect(QRectF(x, y, width, height));
    strokePath(m_state.transform.map(path));
}

QFont CanvasContext::qtFont() const
{
    static const QRegularExpression size(QStringLiteral(R"(([\d.]+)(px|pt)\s+(.+)$)"));
    QFont font(QStringLiteral("sans-serif"));
    font.setStyleHint(QFont::SansSerif);
    font.setPixelSize(10);
    const QRegularExpressionMatch match = size.match(m_state.font);
    if (match.hasMatch()) {
        const double pixels = match.captured(1).toDouble() * (match.captured(2) == QLatin1String("pt") ? 4.0 / 3 : 1);
        font.setPixelSize(std::clamp(int(std::lround(pixels)), 1, 1000));
        font.setFamily(match.captured(3).section(QLatin1Char(','), 0, 0).remove(QLatin1Char('"')).remove(QLatin1Char('\'')));
    }
    font.setBold(m_state.font.contains(QLatin1String("bold")));
    font.setItalic(m_state.font.contains(QLatin1String("italic")));
    return font;
}

QVariantMap CanvasContext::measureText(const QString &text) const
{
    return {{QStringLiteral("width"), QFontMetricsF(qtFont()).horizontalAdvance(text)}};
}

void CanvasContext::drawText(const QString &text, double x, double y, bool outline)
{
    const QFont font = qtFont();
    const QFontMetricsF metrics(font);
    const double width = metrics.horizontalAdvance(text);
    if (m_state.textAlign == QLatin1String("center"))
        x -= width / 2;
    else if (m_state.textAlign == QLatin1String("right") || m_state.textAlign == QLatin1String("end"))
        x -= width;
    if (m_state.textBaseline == QLatin1String("top") || m_state.textBaseline == QLatin1String("hanging"))
        y += metrics.ascent();
    else if (m_state.textBaseline == QLatin1String("middle"))
        y += (metrics.ascent() - metrics.descent()) / 2;
    else if (m_state.textBaseline == QLatin1String("bottom"))
        y -= metrics.descent();

    QPainterPath path;
    path.addText(QPointF(x, y), font, text);
    path = m_state.transform.map(path);
    if (outline) {
        strokePath(path);
    } else {
        std::swap(m_path, path);
        fill();
        std::swap(m_path, path);
    }
}

QObject *CanvasContext::createLinearGradient(double x1, double y1, double x2, double y2)
{
    return new CanvasGradient(QLinearGradient(x1, y1, x2, y2));
}

QObject *CanvasContext::createRadialGradient(double x1, double y1, double r1, double x2, double y2, double r2)
{
    return new CanvasGradient(QRadialGradient(QPointF(x2, y2), r2, QPointF(x1, y1), r1));
}

} // namespace flaci::generator
