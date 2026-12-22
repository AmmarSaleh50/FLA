#include "treeview.h"
#include "gui/theme.h"

#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>

namespace flaci::gui {

using grammars::TreeNode;

namespace {

constexpr int Margin = 20;
const ThemeColor NonterminalFill{{0xFF, 0xF0, 0xF0}, {0x45, 0x30, 0x28}};
const ThemeColor LineColor{{0, 0, 0x66}, {0x9A, 0xB0, 0xE0}};
const ThemeColor CurrentZoom{{0xaa, 0xaa, 0xaa}, {0x8A, 0x90, 0x96}};

QFont nodeFont()
{
    QFont font(QStringLiteral("Arial"));
    font.setPixelSize(13);
    return font;
}

void drawLines(QPainter &painter, const TreeNode &node)
{
    for (const TreeNode &child : node.children) {
        if (!child.visible)
            continue;
        const QPointF start = node.childrenConnector();
        const QPointF end = child.parentConnector();
        const double middle = (start.y() + end.y()) / 2;
        painter.drawPolyline(QPolygonF{start, {start.x(), middle}, {end.x(), middle}, end});
        drawLines(painter, child);
    }
}

void drawNodes(QPainter &painter, const TreeNode &node)
{
    if (node.visible) {
        const QFontMetricsF metrics(painter.font());
        const bool nonterminal = node.kind == TreeNode::Nonterminal;
        const double padding = nonterminal ? 5 : 3;
        const QString text = node.kind == TreeNode::Epsilon
            ? QStringLiteral("ε")
            : metrics.elidedText(node.symbol, Qt::ElideRight, TreeNode::Width - 2 * padding - 2);
        if (node.kind != TreeNode::Epsilon) {
            const double width = std::max(metrics.horizontalAdvance(text), 4.0) + 2 * padding;
            painter.setPen(nonterminal ? color::Strong() : color::Weak());
            painter.setBrush(nonterminal ? NonterminalFill() : color::SurfaceDim());
            painter.drawRect(QRectF(node.rect().center().x() - width / 2, node.top + 0.5, width,
                                    TreeNode::Height - 1));
        }
        painter.setPen(nonterminal ? color::Nonterminal() : color::Strong());
        painter.drawText(node.rect(), Qt::AlignCenter | Qt::TextSingleLine, text);
    }
    for (const TreeNode &child : node.children)
        drawNodes(painter, child);
}

void drawTree(QPainter &painter, const TreeNode &tree)
{
    painter.setRenderHint(QPainter::TextAntialiasing);
    painter.setFont(nodeFont());
    painter.setPen(LineColor());
    drawLines(painter, tree);
    drawNodes(painter, tree);
}

QSizeF treeSize(const TreeNode &tree)
{
    const QRectF bounds = grammars::treeBounds(tree);
    return {bounds.right() + Margin, bounds.bottom() + Margin};
}

} // namespace

QImage treeImage(const TreeNode &tree, qreal scale)
{
    const LightColors light;
    QImage image((treeSize(tree) * scale).toSize(), QImage::Format_ARGB32_Premultiplied);
    if (image.isNull())
        throw Error(QStringLiteral("The picture is too large."));
    image.fill(Qt::white);
    QPainter painter(&image);
    painter.scale(scale, scale);
    drawTree(painter, tree);
    return image;
}

class TreeView::Canvas : public QWidget {
public:
    std::optional<TreeNode> tree;
    int zoom = 100;

    void updateSize()
    {
        resize(tree ? (treeSize(*tree) * zoom / 100.0).toSize() : QSize(1, 1));
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        if (!tree)
            return;
        QPainter painter(this);
        painter.scale(zoom / 100.0, zoom / 100.0);
        drawTree(painter, *tree);
    }
};

/// Six bars of increasing height for 25 % to 150 %.
class TreeView::ZoomBar : public QWidget {
public:
    explicit ZoomBar(TreeView *view) : QWidget(view), m_view(view)
    {
        setFixedSize(6 * Step, 24);
        setCursor(Qt::PointingHandCursor);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        for (int i = 0; i < 6; ++i) {
            const int barHeight = 4 * (i + 1);
            painter.fillRect(i * Step, height() - barHeight, 16, barHeight,
                             m_view->zoom() == 25 * (i + 1) ? CurrentZoom() : color::Border());
        }
    }
    void mousePressEvent(QMouseEvent *event) override
    {
        m_view->setZoom(25 * (std::clamp(event->pos().x() / Step, 0, 5) + 1));
    }

private:
    static constexpr int Step = 20;
    TreeView *m_view;
};

TreeView::TreeView(QWidget *parent) : QScrollArea(parent)
{
    setFrameShape(QFrame::NoFrame);
    setThemedStyle(this, QStringLiteral("QScrollArea { background: @Surface; }"));
    setThemedStyle(viewport(), QStringLiteral("background: @Surface;"));
    m_canvas = new Canvas;
    setWidget(m_canvas);
    m_zoomBar = new ZoomBar(this);
}

void TreeView::setTree(const TreeNode &tree)
{
    m_canvas->tree = tree;
    m_canvas->updateSize();
}

void TreeView::clear()
{
    m_canvas->tree.reset();
    m_canvas->updateSize();
}

int TreeView::zoom() const { return m_canvas->zoom; }

void TreeView::setZoom(int percent)
{
    m_canvas->zoom = percent;
    m_canvas->updateSize();
    m_zoomBar->update();
}

void TreeView::resizeEvent(QResizeEvent *event)
{
    QScrollArea::resizeEvent(event);
    m_zoomBar->move(viewport()->width() - m_zoomBar->width() - 10, viewport()->height() - m_zoomBar->height() - 10);
    m_zoomBar->raise();
}

} // namespace flaci::gui
