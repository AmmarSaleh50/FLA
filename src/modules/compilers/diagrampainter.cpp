#include "diagrampainter.h"
#include "gui/theme.h"

#include <QFontMetricsF>
#include <QPainter>

namespace flaci::gui {

using tdiag::Element;
using tdiag::ElementType;
using tdiag::GridSize;

namespace {

const QColor SelectedBackground{255, 251, 168};
const QColor HighlightColor{25, 118, 210};
const QColor DockColor{0, 128, 0};
const QColor Shadow{0, 0, 0, 51};
constexpr int FontSize = 16;
constexpr int MinimumFontSize = 10;
constexpr double CommentPadding = 5;
constexpr double CommentWidth = 280;
constexpr int CommentFlags = Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap;

enum Border { Left = 1, Right = 2, Top = 4, Bottom = 8 };

struct Block {
    enum Content { Text, Arrow, Gear };
    int x; ///< grid cell
    int y;
    int borders;
    Content content = Text;
    QString text;
    int docks = 0; ///< Border flags of the connected sides
};

int dockFlags(int left, int right, int top, int bottom)
{
    return (left ? Left : 0) | (right ? Right : 0) | (top ? Top : 0) | (bottom ? Bottom : 0);
}

QList<Block> blocksOf(const Element &e)
{
    const int foot = dockFlags(e.dockedBottomLeft, e.dockedBottomRight, 0, e.dockedBottom);
    switch (e.type) {
    case ElementType::Compiler:
        return {{0, 0, Left | Top | Bottom, Block::Text, e.input, dockFlags(e.dockedLeft, 0, 0, 0)},
                {1, 0, Top, Block::Arrow, {}, 0},
                {2, 0, Right | Top | Bottom, Block::Text, e.output, dockFlags(0, e.dockedRight, 0, 0)},
                {1, 1, Left | Right | Bottom, Block::Text, e.written, foot}};
    case ElementType::Interpreter:
        return {{0, 0, Left | Top | Right, Block::Text, e.input, dockFlags(0, 0, e.dockedTop, 0)},
                {0, 1, Left | Right, Block::Gear, {}, 0},
                {0, 2, Left | Right | Bottom, Block::Text, e.written, foot}};
    case ElementType::Program:
        return {{0, 0, Left | Top | Right, Block::Text, e.name, dockFlags(e.dockedLeft, e.dockedRight, 0, 0)},
                {0, 1, Left | Right | Bottom, Block::Text, e.written, foot}};
    case ElementType::Io:
        return {{0, 0, Left | Top | Right | Bottom, Block::Text, e.name,
                 dockFlags(e.dockedLeft, e.dockedRight, 0, 0)}};
    case ElementType::Comment: break;
    }
    return {};
}

/// Cell of the triangle that marks elements executable by the machine.
std::optional<QPoint> triangleCell(const Element &e)
{
    if (!e.isExecutable())
        return {};
    switch (e.type) {
    case ElementType::Compiler: return QPoint(1, 2);
    case ElementType::Interpreter: return QPoint(0, 3);
    case ElementType::Program: return QPoint(0, 2);
    default: return {};
    }
}

QRectF cellRect(int x, int y) { return QRectF(x * GridSize, y * GridSize, GridSize, GridSize); }

/// Like "white-space: pre-line": spaces collapse, line breaks are kept.
QString commentText(const Element &e)
{
    QStringList lines = e.name.split(QLatin1Char('\n'));
    for (QString &line : lines)
        line = line.simplified();
    return lines.join(QLatin1Char('\n'));
}

void drawText(QPainter &painter, const QRectF &cell, const QString &text)
{
    // long names are reduced in size to keep them readable inside the block
    QFont font = diagramFont();
    const double available = GridSize - 4;
    while (font.pixelSize() > MinimumFontSize && QFontMetricsF(font).horizontalAdvance(text) > available)
        font.setPixelSize(font.pixelSize() - 1);
    painter.setFont(font);
    painter.drawText(cell, Qt::AlignCenter, QFontMetricsF(font).elidedText(text, Qt::ElideRight, available));
}

void drawContent(QPainter &painter, const QRectF &cell, const Block &block)
{
    painter.setPen(QColor(0x21, 0x21, 0x21));
    switch (block.content) {
    case Block::Text: drawText(painter, cell, block.text); break;
    case Block::Arrow: {
        const QPointF c = cell.center();
        painter.setPen(QPen(QColor(0x21, 0x21, 0x21), 2.5, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin));
        painter.drawLine(c - QPointF(17, 0), c + QPointF(16, 0));
        painter.drawPolyline(QPolygonF{c + QPointF(9, -7), c + QPointF(16, 0), c + QPointF(9, 7)});
        break;
    }
    case Block::Gear: {
        QFont font = diagramFont();
        font.setPixelSize(FontSize * 3 / 2);
        painter.setFont(font);
        painter.drawText(cell.adjusted(6, 0, 0, -3), Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("["));
        painter.drawText(cell.adjusted(0, 0, -6, -3), Qt::AlignRight | Qt::AlignVCenter, QStringLiteral("]"));
        painter.setFont(iconFont(FontSize));
        painter.drawText(cell, Qt::AlignCenter, QString(QChar(fa::Cog)));
        break;
    }
    }
}

void drawBorders(QPainter &painter, const QRectF &cell, int borders, bool dashed)
{
    QPen pen(color::Stroke, 1);
    if (dashed)
        pen.setDashPattern({3, 3});
    painter.setPen(pen);
    const QRectF r = cell.adjusted(0.5, 0.5, -0.5, -0.5);
    if (borders & Left)
        painter.drawLine(r.topLeft(), r.bottomLeft());
    if (borders & Right)
        painter.drawLine(r.topRight(), r.bottomRight());
    if (borders & Top)
        painter.drawLine(r.topLeft(), r.topRight());
    if (borders & Bottom)
        painter.drawLine(r.bottomLeft(), r.bottomRight());
}

void drawDocks(QPainter &painter, const QRectF &cell, int docks)
{
    if (docks & Left)
        painter.fillRect(QRectF(cell.left(), cell.top() + 24, 5, 3), DockColor);
    if (docks & Right)
        painter.fillRect(QRectF(cell.right() - 5, cell.top() + 24, 5, 3), DockColor);
    if (docks & Top)
        painter.fillRect(QRectF(cell.left() + 24, cell.top(), 3, 5), DockColor);
    if (docks & Bottom)
        painter.fillRect(QRectF(cell.left() + 24, cell.bottom() - 5, 3, 5), DockColor);
}

QColor mix(const QColor &a, const QColor &b, double amount)
{
    const auto channel = [amount](int from, int to) { return int(from + (to - from) * amount); };
    return {channel(a.red(), b.red()), channel(a.green(), b.green()), channel(a.blue(), b.blue())};
}

} // namespace

QFont diagramFont()
{
    QFont font;
    font.setFamilies({QStringLiteral("Roboto"), QStringLiteral("Segoe UI"), QStringLiteral("sans-serif")});
    font.setPixelSize(FontSize);
    return font;
}

QRectF elementRect(const Element &e)
{
    if (e.type == ElementType::Comment) {
        const QRectF text = QFontMetricsF(diagramFont())
                                .boundingRect(QRectF(0, 0, CommentWidth, 100000), CommentFlags, commentText(e));
        // an empty comment can still be selected
        return QRectF(0, 0, std::max(20.0, text.width()) + 2 * CommentPadding + 1,
                      std::max(20.0, text.height()) + 2 * CommentPadding);
    }
    QRectF rect;
    for (const Block &block : blocksOf(e))
        rect |= cellRect(block.x, block.y);
    if (const auto triangle = triangleCell(e))
        rect |= cellRect(triangle->x(), triangle->y());
    return rect;
}

bool elementContains(const Element &e, const QPointF &point)
{
    if (e.type == ElementType::Comment)
        return elementRect(e).contains(point);
    for (const Block &block : blocksOf(e))
        if (cellRect(block.x, block.y).contains(point))
            return true;
    const auto triangle = triangleCell(e);
    return triangle && cellRect(triangle->x(), triangle->y()).contains(point);
}

void drawElement(QPainter &painter, const Element &e, const ElementStyle &style)
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    const QColor base = style.selected ? SelectedBackground : QColor(Qt::white);
    if (e.type == ElementType::Comment) {
        const QRectF rect = elementRect(e);
        if (style.selected)
            painter.fillRect(rect, SelectedBackground);
        painter.setFont(diagramFont());
        painter.setPen(QColor(0x21, 0x21, 0x21));
        painter.drawText(rect.adjusted(CommentPadding, CommentPadding, 0, 0), CommentFlags, commentText(e));
        painter.restore();
        return;
    }
    const QList<Block> blocks = blocksOf(e);
    for (const Block &block : blocks)
        painter.fillRect(cellRect(block.x, block.y).translated(2, 2), Shadow);
    for (const Block &block : blocks)
        painter.fillRect(cellRect(block.x, block.y), mix(base, HighlightColor, style.highlight));
    for (const Block &block : blocks) {
        const QRectF cell = cellRect(block.x, block.y);
        drawBorders(painter, cell, block.borders, style.dashed);
        drawContent(painter, cell, block);
        if (style.docks)
            drawDocks(painter, cell, block.docks);
    }
    if (const auto cell = triangleCell(e)) {
        const QPointF origin = cellRect(cell->x(), cell->y()).topLeft();
        painter.setPen(Qt::NoPen);
        painter.setBrush(color::Stroke);
        painter.drawPolygon(QPolygonF{origin, origin + QPointF(50, 0), origin + QPointF(25, 15)});
    }
    painter.restore();
}

} // namespace flaci::gui
