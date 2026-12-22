#include "railroad.h"
#include "core/i18n.h"
#include "gui/theme.h"

#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>
#include <vector>

namespace flaci::gui {

namespace {

constexpr double Spacing = 10;
constexpr double Radius = 10;
const ThemeColor AnchorColor{{0x6b, 0x66, 0x59}, {0x6b, 0x66, 0x59}};
const ThemeColor EscapeColor{{0xba, 0xda, 0x55}, {0x4C, 0x61, 0x12}};
const ThemeColor LiteralColor{Qt::white, {0x3E, 0x45, 0x4D}};
const ThemeColor SetColor{{0xcb, 0xcb, 0xba}, {0x2C, 0x2F, 0x2A}};

QFont textFont(int size, bool bold = false)
{
    QFont font(QStringLiteral("Segoe UI"));
    font.setPixelSize(size);
    font.setBold(bold);
    return font;
}

QSizeF textSize(const QString &text, const QFont &font)
{
    const QFontMetricsF metrics(font);
    return {metrics.horizontalAdvance(text), metrics.height()};
}

void drawLine(QPainter &p, const QPointF &from, const QPointF &to, bool arrow = false)
{
    p.setPen(QPen(color::Strong(), 2, Qt::SolidLine, Qt::FlatCap));
    p.drawLine(from, to);
    if (!arrow || from == to)
        return;
    const QPointF direction = (to - from) / std::hypot(to.x() - from.x(), to.y() - from.y());
    const QPointF normal(-direction.y(), direction.x());
    p.setPen(Qt::NoPen);
    p.setBrush(color::Strong());
    p.drawPolygon(QPolygonF({to, to - direction * 6 + normal * 3.5, to - direction * 6 - normal * 3.5}));
}

} // namespace

/// Laid out part of the diagram. `offset` is the height at which the line enters and leaves.
class RailroadBox {
public:
    virtual ~RailroadBox() = default;
    virtual void draw(QPainter &p, const QPointF &at) const = 0;
    QSizeF size;
    double offset = 0;
};

namespace {

using BoxPtr = std::unique_ptr<RailroadBox>;
BoxPtr createBox(const RegexNode &node);

class TextBox : public RailroadBox {
public:
    TextBox(const QString &text, const ThemeColor &fill, const ThemeColor &color, double radius)
        : m_text(text), m_fill(fill), m_color(color), m_radius(radius)
    {
        size = textSize(text, textFont(14)) + QSizeF(10, 10);
        offset = size.height() / 2;
    }
    void draw(QPainter &p, const QPointF &at) const override
    {
        p.setPen(Qt::NoPen);
        p.setBrush(m_fill());
        p.drawRoundedRect(QRectF(at, size), m_radius, m_radius);
        p.setPen(m_color());
        p.setFont(textFont(14));
        p.drawText(QRectF(at, size), Qt::AlignCenter, m_text);
    }

private:
    QString m_text;
    ThemeColor m_fill, m_color;
    double m_radius;
};

class RangeBox : public RailroadBox {
public:
    explicit RangeBox(const RegexNode &node)
        : m_first(createBox(node.children[0])), m_last(createBox(node.children[1])),
          m_dash(textSize(QStringLiteral("-"), textFont(14, true)).width())
    {
        size = {m_first->size.width() + m_dash + m_last->size.width() + 10,
                std::max(m_first->size.height(), m_last->size.height())};
        offset = size.height() / 2;
    }
    void draw(QPainter &p, const QPointF &at) const override
    {
        m_first->draw(p, at);
        m_last->draw(p, at + QPointF(size.width() - m_last->size.width(), 0));
        p.setPen(color::Strong());
        p.setFont(textFont(14, true));
        p.drawText(QRectF(at.x() + m_first->size.width(), at.y(), m_dash + 10, size.height()), Qt::AlignCenter,
                   QStringLiteral("-"));
    }

private:
    BoxPtr m_first, m_last;
    double m_dash;
};

class SetBox : public RailroadBox {
public:
    explicit SetBox(const RegexNode &node) : m_label(node.negated ? T("REGEXPEDIT.RAILROAD.NONEOF") : T("REGEXPEDIT.RAILROAD.ONEOF"))
    {
        m_labelSize = textSize(m_label, textFont(12));
        double width = 0, height = 0;
        for (const RegexNode &child : node.children) {
            m_items.push_back(createBox(child));
            width = std::max(width, m_items.back()->size.width());
            height += m_items.back()->size.height() + Spacing;
        }
        m_frame = {std::max(width + 10, m_labelSize.width()), std::max(0.0, height - Spacing) + 10};
        size = {m_frame.width(), m_frame.height() + m_labelSize.height()};
        offset = m_labelSize.height() + m_frame.height() / 2;
    }
    void draw(QPainter &p, const QPointF &at) const override
    {
        p.setPen(color::Strong());
        p.setFont(textFont(12));
        p.drawText(QRectF(at, m_labelSize), Qt::AlignCenter | Qt::TextDontClip, m_label);
        const QPointF frame = at + QPointF(0, m_labelSize.height());
        p.setPen(Qt::NoPen);
        p.setBrush(SetColor());
        p.drawRoundedRect(QRectF(frame, m_frame), 3, 3);
        double y = frame.y() + 5;
        for (const BoxPtr &item : m_items) {
            item->draw(p, {at.x() + (size.width() - item->size.width()) / 2, y});
            y += item->size.height() + Spacing;
        }
    }

private:
    QString m_label;
    QSizeF m_labelSize, m_frame;
    std::vector<BoxPtr> m_items;
};

class SequenceBox : public RailroadBox {
public:
    explicit SequenceBox(const RegexNode &node)
    {
        double below = 0, width = 0;
        for (const RegexNode &child : node.children) {
            m_items.push_back(createBox(child));
            const RailroadBox &box = *m_items.back();
            width += box.size.width() + Spacing;
            offset = std::max(offset, box.offset);
            below = std::max(below, box.size.height() - box.offset);
        }
        if (m_items.empty()) { // an empty alternative is just a line
            size = {2 * Spacing, Spacing};
            offset = Spacing / 2;
            return;
        }
        size = {width - Spacing, offset + below};
    }
    void draw(QPainter &p, const QPointF &at) const override
    {
        if (m_items.empty())
            drawLine(p, at + QPointF(0, offset), at + QPointF(size.width(), offset));
        double x = at.x();
        for (size_t i = 0; i < m_items.size(); ++i) {
            if (i > 0)
                drawLine(p, {x - Spacing, at.y() + offset}, {x, at.y() + offset}, true);
            m_items[i]->draw(p, {x, at.y() + offset - m_items[i]->offset});
            x += m_items[i]->size.width() + Spacing;
        }
    }

private:
    std::vector<BoxPtr> m_items;
};

class AlternationBox : public RailroadBox {
public:
    explicit AlternationBox(const RegexNode &node)
    {
        double width = 0, height = -Spacing;
        for (const RegexNode &child : node.children) {
            m_items.push_back(createBox(child));
            width = std::max(width, m_items.back()->size.width());
            height += m_items.back()->size.height() + Spacing;
        }
        const bool single = m_items.size() == 1;
        size = {width + (single ? 0 : 4 * Radius), height};
        offset = single ? m_items[0]->offset : height / 2;
    }
    void draw(QPainter &p, const QPointF &at) const override
    {
        double y = at.y();
        for (const BoxPtr &item : m_items) {
            const QPointF position(at.x() + (size.width() - item->size.width()) / 2, y);
            if (m_items.size() > 1) {
                const double lineY = y + item->offset;
                connect(p, {at.x(), at.y() + offset}, {position.x(), lineY}, 1);
                connect(p, {at.x() + size.width(), at.y() + offset}, {position.x() + item->size.width(), lineY}, -1);
            }
            item->draw(p, position);
            y += item->size.height() + Spacing;
        }
    }

private:
    /// Curve from the common point to the line of one alternative; `side` is 1 on the left.
    static void connect(QPainter &p, const QPointF &from, const QPointF &to, int side)
    {
        const double direction = to.y() < from.y() ? -1 : 1;
        const double turn = from.x() + side * Radius;
        const QPointF end(from.x() + side * 2 * Radius, to.y());
        QPainterPath path(from);
        if (std::abs(to.y() - from.y()) >= 1.5 * Radius) {
            path.quadTo({turn, from.y()}, {turn, from.y() + direction * Radius});
            path.lineTo(turn, to.y() - direction * Radius);
            path.quadTo({turn, to.y()}, end);
        } else {
            path.cubicTo({turn, from.y()}, {turn, to.y()}, end);
        }
        p.setPen(QPen(color::Strong(), 2));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
        drawLine(p, end, to, side == 1);
    }

    std::vector<BoxPtr> m_items;
};

class RepeatBox : public RailroadBox {
public:
    explicit RepeatBox(const RegexNode &node)
        : m_item(createBox(node.children[0])), m_skip(node.minimum == 0), m_loop(node.maximum < 0 || node.maximum > 1)
    {
        const bool simple = node.maximum < 0 && node.minimum <= 1;
        if (m_loop && !simple) {
            const QString minimum = QString::number(node.minimum);
            if (node.maximum < 0)
                m_text = minimum + T("REGEXPEDIT.RAILROAD.TIMES");
            else if (node.minimum == node.maximum)
                m_text = minimum + QStringLiteral("×");
            else if (node.minimum > 0)
                m_text = minimum + QStringLiteral("...") + QString::number(node.maximum);
            else
                m_text = T("REGEXPEDIT.RAILROAD.UPTOTIMES", {{QStringLiteral("TIMES"), QString::number(node.maximum)}});
        }
        size = m_item->size;
        offset = m_item->offset;
        if (m_skip) {
            size += QSizeF(4 * Radius, Radius);
            offset += Radius;
        }
        if (m_loop)
            size += QSizeF(2 * Radius, Radius);
        if (!m_text.isEmpty()) {
            m_textSize = textSize(m_text, textFont(12));
            size = {std::max(size.width(), m_textSize.width()), size.height() + m_textSize.height()};
        }
    }
    void draw(QPainter &p, const QPointF &at) const override
    {
        const double lineY = at.y() + offset;
        const double right = at.x() + size.width();
        const QRectF item({at.x() + (size.width() - m_item->size.width()) / 2, at.y() + (m_skip ? Radius : 0)},
                          m_item->size);
        drawLine(p, {at.x(), lineY}, {item.left(), lineY});
        drawLine(p, {item.right(), lineY}, {right, lineY});
        p.setBrush(Qt::NoBrush);
        const QPen pen(color::Strong(), 2);
        if (m_skip) {
            QPainterPath path(QPointF(at.x(), lineY));
            path.quadTo({at.x() + Radius, lineY}, {at.x() + Radius, lineY - Radius});
            path.lineTo(at.x() + Radius, item.top());
            path.quadTo({at.x() + Radius, at.y()}, {at.x() + 2 * Radius, at.y()});
            path.lineTo(right - 2 * Radius, at.y());
            path.quadTo({right - Radius, at.y()}, {right - Radius, item.top()});
            path.lineTo(right - Radius, lineY - Radius);
            path.quadTo({right - Radius, lineY}, {right, lineY});
            p.setPen(pen);
            p.drawPath(path);
            const double middle = at.x() + size.width() / 2;
            drawLine(p, {middle - 4, at.y()}, {middle + 4, at.y()}, true);
        }
        if (m_loop) {
            const double bottom = item.bottom() + Radius;
            p.setBrush(Qt::NoBrush);
            QPainterPath path(QPointF(item.right(), lineY));
            path.quadTo({item.right() + Radius, lineY}, {item.right() + Radius, lineY + Radius});
            path.lineTo(item.right() + Radius, item.bottom());
            path.quadTo({item.right() + Radius, bottom}, {item.right(), bottom});
            path.lineTo(item.left(), bottom);
            path.quadTo({item.left() - Radius, bottom}, {item.left() - Radius, item.bottom()});
            path.lineTo(item.left() - Radius, lineY + Radius);
            path.quadTo({item.left() - Radius, lineY}, {item.left(), lineY});
            p.setPen(pen);
            p.drawPath(path);
            const double middle = item.center().x();
            drawLine(p, {middle + 4, bottom}, {middle - 4, bottom}, true);
        }
        if (!m_text.isEmpty()) {
            p.setPen(color::Strong());
            p.setFont(textFont(12));
            p.drawText(QRectF({right - m_textSize.width(), at.y() + size.height() - m_textSize.height()}, m_textSize),
                       Qt::AlignCenter | Qt::TextDontClip, m_text);
        }
        m_item->draw(p, item.topLeft());
    }

private:
    BoxPtr m_item;
    bool m_skip, m_loop;
    QString m_text;
    QSizeF m_textSize;
};

/// Captured group or lookahead with a dashed frame and a caption.
class GroupBox : public RailroadBox {
public:
    explicit GroupBox(const RegexNode &node) : m_item(createBox(node.children[0]))
    {
        m_label = node.lookahead == RegexNode::Positive ? QStringLiteral("Positive Lookahead")
            : node.lookahead == RegexNode::Negative
            ? QStringLiteral("Negative Lookahead")
            : T("REGEXPEDIT.RAILROAD.GROUP", {{QStringLiteral("GROUP"), QString::number(node.number)}});
        m_labelSize = textSize(m_label, textFont(12));
        m_frame = m_item->size + QSizeF(2 * Spacing, 2 * Spacing);
        size = {std::max(m_frame.width(), m_labelSize.width()), m_frame.height() + m_labelSize.height()};
        offset = m_labelSize.height() + Spacing + m_item->offset;
    }
    void draw(QPainter &p, const QPointF &at) const override
    {
        p.setPen(color::Strong());
        p.setFont(textFont(12));
        p.drawText(QRectF(at, m_labelSize), Qt::AlignCenter | Qt::TextDontClip, m_label);
        const QPointF frame = at + QPointF(0, m_labelSize.height());
        p.setPen(QPen(QColor(0xa0, 0xa0, 0xa0), 2, Qt::DashLine));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(frame, m_frame), 3, 3);
        const QPointF item = frame + QPointF(Spacing, Spacing);
        const double lineY = at.y() + offset;
        drawLine(p, {at.x(), lineY}, {item.x(), lineY});
        drawLine(p, {item.x() + m_item->size.width(), lineY}, {at.x() + size.width(), lineY});
        m_item->draw(p, item);
    }

private:
    BoxPtr m_item;
    QString m_label;
    QSizeF m_labelSize, m_frame;
};

QString escapeLabel(const QString &escape)
{
    static const QHash<QChar, QString> names{
        {u'w', QStringLiteral("word")},           {u'W', QStringLiteral("non_word")},
        {u'd', QStringLiteral("digit")},          {u'D', QStringLiteral("non_digit")},
        {u's', QStringLiteral("white_space")},    {u'S', QStringLiteral("non_white_space")},
        {u'b', QStringLiteral("word_boundary")},  {u'B', QStringLiteral("non_word_boundary")},
        {u'n', QStringLiteral("line_feed")},      {u'r', QStringLiteral("carriage_return")},
        {u't', QStringLiteral("tab")},            {u'f', QStringLiteral("form_feed")},
        {u'v', QStringLiteral("vertical_tab")},   {u'0', QStringLiteral("null")}};
    const QString code = escape.mid(1).toUpper();
    if (escape[0] == QLatin1Char('u')) return QStringLiteral("U+") + code;
    if (escape[0] == QLatin1Char('x')) return QStringLiteral("0x") + code;
    if (escape[0] == QLatin1Char('c')) return QStringLiteral("Ctrl-") + code;
    return names.value(escape[0]);
}

BoxPtr createBox(const RegexNode &node)
{
    const auto anchor = [](const QString &text) { return std::make_unique<TextBox>(text, AnchorColor, Qt::white, 0); };
    const auto escaped = [](const QString &text) {
        return std::make_unique<TextBox>(text, EscapeColor, color::Strong, 3);
    };
    switch (node.kind) {
    case RegexNode::Alternation: return std::make_unique<AlternationBox>(node);
    case RegexNode::Sequence: return std::make_unique<SequenceBox>(node);
    case RegexNode::Literal: return std::make_unique<TextBox>(node.text, LiteralColor, color::Stroke, 3);
    case RegexNode::Any: return anchor(T("REGEXPEDIT.RAILROAD.ANYCHARACTER"));
    case RegexNode::LineStart: return anchor(T("REGEXPEDIT.RAILROAD.STARTOFLINE"));
    case RegexNode::LineEnd: return anchor(T("REGEXPEDIT.RAILROAD.ENDOFLINE"));
    case RegexNode::Escape: return escaped(escapeLabel(node.text));
    case RegexNode::Reference:
        return escaped(T("REGEXPEDIT.RAILROAD.REFERENCEGROUP", {{QStringLiteral("GROUP"), QString::number(node.number)}}));
    case RegexNode::Set: return std::make_unique<SetBox>(node);
    case RegexNode::Range: return std::make_unique<RangeBox>(node);
    case RegexNode::Repeat: return std::make_unique<RepeatBox>(node);
    case RegexNode::Group:
        if (node.number == 0 && node.lookahead == RegexNode::None)
            return createBox(node.children[0]);
        return std::make_unique<GroupBox>(node);
    }
    return nullptr;
}

} // namespace

RailroadDiagram::RailroadDiagram(QWidget *parent) : QWidget(parent)
{
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}

RailroadDiagram::~RailroadDiagram() = default;

void RailroadDiagram::setExpression(const RegexNode &expression)
{
    m_root = createBox(expression);
    updateGeometry();
    adjustSize();
    update();
}

void RailroadDiagram::clear()
{
    m_root.reset();
    updateGeometry();
    adjustSize();
    update();
}

QSize RailroadDiagram::sizeHint() const
{
    return m_root ? (m_root->size + QSizeF(80, 20)).toSize() + QSize(1, 1) : QSize(0, 0);
}

void RailroadDiagram::paintEvent(QPaintEvent *)
{
    if (!m_root)
        return;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QPointF at(40, 10);
    const double y = at.y() + m_root->offset;
    const double right = at.x() + m_root->size.width();
    drawLine(p, {0, y}, {15, y}, true);
    drawLine(p, {20, y}, {at.x(), y});
    drawLine(p, {right, y}, {right + 15, y}, true);
    p.setPen(QPen(color::Strong(), 2));
    p.setBrush(AnchorColor());
    p.drawEllipse(QPointF(20, y), 5, 5);
    p.setBrush(LiteralColor());
    p.drawEllipse(QPointF(right + 20, y), 5, 5);
    m_root->draw(p, at);
}

} // namespace flaci::gui
