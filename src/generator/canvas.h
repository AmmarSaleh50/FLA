// 2D context of the canvas element for scripts, drawing with QPainter.
#pragma once
#include <functional>
#include <QColor>
#include <QFont>
#include <QGradient>
#include <QImage>
#include <QJSValue>
#include <QObject>
#include <QPainterPath>
#include <QTransform>
#include <QVariantMap>

class QPainter;

namespace flaci::generator {

class CanvasGradient : public QObject {
    Q_OBJECT
public:
    explicit CanvasGradient(const QGradient &gradient) : m_gradient(gradient) {}
    Q_INVOKABLE void addColorStop(double position, const QString &color);
    const QGradient &gradient() const { return m_gradient; }

private:
    QGradient m_gradient;
};

class CanvasContext : public QObject {
    Q_OBJECT
    Q_PROPERTY(QJSValue canvas READ canvas WRITE setCanvas)
    Q_PROPERTY(QJSValue fillStyle READ fillStyle WRITE setFillStyle)
    Q_PROPERTY(QJSValue strokeStyle READ strokeStyle WRITE setStrokeStyle)
    Q_PROPERTY(double lineWidth READ lineWidth WRITE setLineWidth)
    Q_PROPERTY(QString lineCap READ lineCap WRITE setLineCap)
    Q_PROPERTY(QString lineJoin READ lineJoin WRITE setLineJoin)
    Q_PROPERTY(double miterLimit READ miterLimit WRITE setMiterLimit)
    Q_PROPERTY(double globalAlpha READ globalAlpha WRITE setGlobalAlpha)
    Q_PROPERTY(QString font READ font WRITE setFont)
    Q_PROPERTY(QString textAlign READ textAlign WRITE setTextAlign)
    Q_PROPERTY(QString textBaseline READ textBaseline WRITE setTextBaseline)
    Q_PROPERTY(QString globalCompositeOperation READ compositeOperation WRITE setCompositeOperation)
    Q_PROPERTY(double shadowOffsetX READ shadowOffsetX WRITE setShadowOffsetX)
    Q_PROPERTY(double shadowOffsetY READ shadowOffsetY WRITE setShadowOffsetY)
    Q_PROPERTY(double shadowBlur READ shadowBlur WRITE setShadowBlur)
    Q_PROPERTY(QString shadowColor READ shadowColor WRITE setShadowColor)
    Q_PROPERTY(double lineDashOffset READ lineDashOffset WRITE setLineDashOffset)
    Q_PROPERTY(bool imageSmoothingEnabled READ isSmooth WRITE setSmooth)

public:
    CanvasContext(int width, int height) { resize(width, height); }
    explicit CanvasContext(const QImage &image) { setImage(image); } ///< loaded picture

    Q_INVOKABLE void resize(int width, int height); ///< clears the picture and resets the state
    Q_INVOKABLE QString toDataURL() const;

    Q_INVOKABLE void save() { m_stack.append(m_state); }
    Q_INVOKABLE void restore();
    Q_INVOKABLE void scale(double x, double y) { m_state.transform.scale(x, y); }
    Q_INVOKABLE void rotate(double angle) { m_state.transform.rotateRadians(angle); }
    Q_INVOKABLE void translate(double x, double y) { m_state.transform.translate(x, y); }
    Q_INVOKABLE void transform(double a, double b, double c, double d, double e, double f);
    Q_INVOKABLE void setTransform(double a, double b, double c, double d, double e, double f);
    Q_INVOKABLE void resetTransform() { m_state.transform = {}; }
    Q_INVOKABLE int pixelWidth() const { return m_image.width(); }
    Q_INVOKABLE int pixelHeight() const { return m_image.height(); }

    // pixels as ImageData with red, green, blue and alpha
    Q_INVOKABLE QJSValue getImageData(double x, double y, double width, double height);
    Q_INVOKABLE QJSValue createImageData(const QJSValue &width, double height = 0);
    Q_INVOKABLE void putImageData(const QJSValue &data, double x, double y);
    /// (image, x, y), (image, x, y, width, height) or (image, sx, sy, sw, sh, x, y, width, height)
    Q_INVOKABLE void drawImage(const QJSValue &image, double a, double b);
    Q_INVOKABLE void drawImage(const QJSValue &image, double a, double b, double c, double d);
    Q_INVOKABLE void drawImage(const QJSValue &image, double sx, double sy, double sw, double sh, double x, double y,
                               double width, double height);
    Q_INVOKABLE QObject *createPattern(const QJSValue &image, const QString &repetition);
    Q_INVOKABLE void setLineDash(const QJSValue &lengths);
    Q_INVOKABLE QJSValue getLineDash();

    Q_INVOKABLE void beginPath() { m_path = {}; }
    Q_INVOKABLE void closePath() { m_path.closeSubpath(); }
    Q_INVOKABLE void moveTo(double x, double y) { m_path.moveTo(map(x, y)); }
    Q_INVOKABLE void lineTo(double x, double y);
    Q_INVOKABLE void quadraticCurveTo(double cx, double cy, double x, double y);
    Q_INVOKABLE void bezierCurveTo(double ax, double ay, double bx, double by, double x, double y);
    Q_INVOKABLE void arcTo(double ax, double ay, double bx, double by, double radius);
    Q_INVOKABLE void rect(double x, double y, double width, double height);
    Q_INVOKABLE void arc(double x, double y, double radius, double start, double end, bool counterclockwise = false);
    Q_INVOKABLE void ellipse(double x, double y, double radiusX, double radiusY, double rotation, double start,
                             double end, bool counterclockwise = false);
    Q_INVOKABLE void fill();
    Q_INVOKABLE void stroke();
    Q_INVOKABLE void clip();
    Q_INVOKABLE bool isPointInPath(double x, double y) const { return m_path.contains(QPointF(x, y)); }

    Q_INVOKABLE void clearRect(double x, double y, double width, double height);
    Q_INVOKABLE void fillRect(double x, double y, double width, double height);
    Q_INVOKABLE void strokeRect(double x, double y, double width, double height);
    Q_INVOKABLE void fillText(const QString &text, double x, double y) { drawText(text, x, y, false); }
    Q_INVOKABLE void strokeText(const QString &text, double x, double y) { drawText(text, x, y, true); }
    Q_INVOKABLE QVariantMap measureText(const QString &text) const;

    Q_INVOKABLE QObject *createLinearGradient(double x1, double y1, double x2, double y2);
    Q_INVOKABLE QObject *createRadialGradient(double x1, double y1, double r1, double x2, double y2, double r2);

private:
    struct State {
        QTransform transform;
        QPainterPath clip;
        bool clipped = false;
        QJSValue fillStyle = QStringLiteral("#000000");
        QJSValue strokeStyle = QStringLiteral("#000000");
        QBrush fill = QColor(Qt::black);
        QBrush stroke = QColor(Qt::black);
        double lineWidth = 1;
        QString lineCap = QStringLiteral("butt");
        QString lineJoin = QStringLiteral("miter");
        double miterLimit = 10;
        double alpha = 1;
        QString font = QStringLiteral("10px sans-serif");
        QString textAlign = QStringLiteral("start");
        QString textBaseline = QStringLiteral("alphabetic");
        QString compositeOperation = QStringLiteral("source-over");
        double shadowOffsetX = 0;
        double shadowOffsetY = 0;
        double shadowBlur = 0;
        QString shadowColor = QStringLiteral("rgba(0, 0, 0, 0)");
        QList<double> dashes;
        double dashOffset = 0;
        bool smooth = true;
    };

    QJSValue canvas() const { return m_canvas; }
    void setCanvas(const QJSValue &canvas) { m_canvas = canvas; }
    QJSValue fillStyle() const { return m_state.fillStyle; }
    void setFillStyle(const QJSValue &style) { setStyle(style, m_state.fillStyle, m_state.fill); }
    QJSValue strokeStyle() const { return m_state.strokeStyle; }
    void setStrokeStyle(const QJSValue &style) { setStyle(style, m_state.strokeStyle, m_state.stroke); }
    static void setStyle(const QJSValue &style, QJSValue &value, QBrush &brush);
    double lineWidth() const { return m_state.lineWidth; }
    void setLineWidth(double width) { if (width > 0) m_state.lineWidth = width; }
    QString lineCap() const { return m_state.lineCap; }
    void setLineCap(const QString &cap) { m_state.lineCap = cap; }
    QString lineJoin() const { return m_state.lineJoin; }
    void setLineJoin(const QString &join) { m_state.lineJoin = join; }
    double miterLimit() const { return m_state.miterLimit; }
    void setMiterLimit(double limit) { if (limit > 0) m_state.miterLimit = limit; }
    double globalAlpha() const { return m_state.alpha; }
    void setGlobalAlpha(double alpha) { if (alpha >= 0 && alpha <= 1) m_state.alpha = alpha; }
    QString font() const { return m_state.font; }
    void setFont(const QString &font) { m_state.font = font; }
    QString textAlign() const { return m_state.textAlign; }
    void setTextAlign(const QString &align) { m_state.textAlign = align; }
    QString textBaseline() const { return m_state.textBaseline; }
    void setTextBaseline(const QString &baseline) { m_state.textBaseline = baseline; }

    QString compositeOperation() const { return m_state.compositeOperation; }
    void setCompositeOperation(const QString &operation);
    double shadowOffsetX() const { return m_state.shadowOffsetX; }
    void setShadowOffsetX(double offset) { m_state.shadowOffsetX = offset; }
    double shadowOffsetY() const { return m_state.shadowOffsetY; }
    void setShadowOffsetY(double offset) { m_state.shadowOffsetY = offset; }
    double shadowBlur() const { return m_state.shadowBlur; }
    void setShadowBlur(double blur) { if (blur >= 0) m_state.shadowBlur = blur; }
    QString shadowColor() const { return m_state.shadowColor; }
    void setShadowColor(const QString &color);
    double lineDashOffset() const { return m_state.dashOffset; }
    void setLineDashOffset(double offset) { m_state.dashOffset = offset; }
    bool isSmooth() const { return m_state.smooth; }
    void setSmooth(bool smooth) { m_state.smooth = smooth; }

    void setImage(const QImage &image);
    QImage imageOf(const QJSValue &image) const; ///< canvas or loaded picture; null if it has no content
    /// Calls `action` with a painter in device coordinates, first for the shadow if there is one.
    void draw(const std::function<void(QPainter &)> &action);

    QPointF map(double x, double y) const { return m_state.transform.map(QPointF(x, y)); }
    void ensureSubpath(double x, double y);
    void prepare(QPainter &painter) const;
    QPen pen() const;
    QFont qtFont() const;
    void strokePath(const QPainterPath &devicePath);
    void drawText(const QString &text, double x, double y, bool outline);

    QImage m_image;
    QPainterPath m_path; ///< in device coordinates
    State m_state;
    QList<State> m_stack;
    QJSValue m_canvas;
};

class CanvasPattern : public QObject {
    Q_OBJECT
public:
    explicit CanvasPattern(const QImage &image) : m_image(image) {}
    const QImage &image() const { return m_image; }

private:
    QImage m_image;
};

/// CSS colour (name, #rgb, #rrggbb, rgb(), rgba()); invalid if unknown.
QColor cssColor(const QString &text);

} // namespace flaci::generator
