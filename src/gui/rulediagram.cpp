#include "rulediagram.h"
#include "core/i18n.h"
#include "theme.h"

#include <QApplication>
#include <QGraphicsDropShadowEffect>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QRegularExpressionValidator>
#include <QTimer>
#include <QToolButton>
#include <ranges>

namespace flaci::gui {

namespace {

constexpr QChar NoBreakSpace(0x00A0);
constexpr int RenameDelay = 500;

// Metrics of the style sheet of the original (views/tdiag/tdiag.css)
constexpr qreal OuterX = 25;           // margin + padding of a rule
constexpr qreal OuterY = 20;           // padding of the area + padding of the first rule
constexpr qreal RuleSpacing = 20;
constexpr qreal RulePadding = 11;      // including the border
constexpr qreal RuleGripHeight = 11;
constexpr qreal NameHeight = 21;
constexpr qreal NameWidth = 175;
constexpr qreal DeleteWidth = 42;
constexpr qreal Indent = 50;           // free space left and right of the alternatives
constexpr qreal RowHeight = 54;
constexpr qreal RowSpacing = 5;
constexpr qreal LineOffset = 26;       // centre of the lines, relative to the row
constexpr qreal FirstElement = 26;
constexpr qreal ElementGap = 24;
constexpr qreal ElementHeight = 41;
constexpr qreal ElementPadding = 11;
constexpr qreal RowEnd = 66;           // space behind the last element
constexpr qreal BubbleSize = 38;
constexpr qreal BottomSpace = 100;

const QColor RuleColor(0xF3, 0xD9, 0xFB);
const QColor TerminalColor(0xff, 0xf6, 0xc6);
const QColor NonterminalColor(0xf1, 0xc6, 0xff);
const QColor BubbleColor(0xF9, 0xEC, 0xFD);
constexpr char16_t TrashGlyph = 0xf014;

QFont baseFont(int pixelSize = 16, bool bold = false)
{
    QFont font(QStringLiteral("Roboto"));
    font.setFamilies({QStringLiteral("Roboto"), QStringLiteral("Segoe UI"), QStringLiteral("sans-serif")});
    font.setPixelSize(pixelSize);
    font.setBold(bold);
    return font;
}

QFont typedTerminalFont()
{
    QFont font(QStringLiteral("Consolas"));
    font.setStyleHint(QFont::Monospace);
    font.setPixelSize(20);
    return font;
}

struct AlternativeLayout {
    QRectF rect;
    QList<QRectF> elements;
    qreal bubbleX() const { return elements.isEmpty() ? rect.left() + FirstElement : elements.last().right() + 6; }
};
struct RuleLayout {
    QRectF rect;
    QRectF name;
    QList<AlternativeLayout> alternatives;
};

struct Layout {
    QList<RuleLayout> rules;
    QSizeF size;

    Layout() = default;
    Layout(const QList<Rule> &source, bool typedTerminals)
    {
        const QFontMetricsF bold(baseFont(16, true));
        const QFontMetricsF typed(typedTerminalFont());
        qreal y = OuterY;
        qreal right = 0;
        for (const Rule &rule : source) {
            RuleLayout box;
            const qreal left = OuterX + RulePadding;
            const qreal nameWidth = std::max(NameWidth, bold.horizontalAdvance(rule.name) + 10);
            box.name = QRectF(left, y + RulePadding, nameWidth, NameHeight);

            qreal rowWidth = 0;
            qreal rowY = box.name.bottom() + RowSpacing;
            const qreal rowX = left + Indent;
            for (const Alternative &alternative : rule.alternatives) {
                AlternativeLayout row;
                qreal x = rowX + FirstElement;
                for (const Symbol &symbol : alternative.symbols) {
                    const qreal textWidth = !symbol.nonterminal && typedTerminals
                        ? typed.horizontalAdvance(symbol.name + QLatin1Char('0'))
                        : bold.horizontalAdvance(symbol.name);
                    row.elements.append(QRectF(x, rowY + LineOffset - ElementHeight / 2,
                                               std::ceil(textWidth) + 2 * ElementPadding, ElementHeight));
                    x = row.elements.last().right() + ElementGap;
                }
                const qreal end = row.elements.isEmpty() ? rowX + 22 : row.elements.last().right();
                row.rect = QRectF(rowX, rowY, 0, RowHeight);
                rowWidth = std::max(rowWidth, end + RowEnd - rowX);
                rowY += RowHeight + RowSpacing;
                box.alternatives.append(row);
            }
            for (AlternativeLayout &row : box.alternatives)
                row.rect.setWidth(rowWidth);
            const qreal inner = std::max(nameWidth + DeleteWidth, Indent + rowWidth + RowSpacing + Indent);
            box.rect = QRectF(OuterX, y, inner + 2 * RulePadding, rowY + RulePadding - y);
            y = box.rect.bottom() + RuleSpacing;
            right = std::max(right, box.rect.right());
            rules.append(box);
        }
        size = QSizeF(right + OuterX + 30, y);
    }

    QRectF rectOf(const RuleSelection &item) const
    {
        if (item.rule < 0 || item.rule >= rules.size())
            return {};
        const RuleLayout &rule = rules[item.rule];
        if (item.alternative < 0)
            return rule.rect;
        if (item.alternative >= rule.alternatives.size())
            return {};
        const AlternativeLayout &alternative = rule.alternatives[item.alternative];
        return item.element < 0 ? alternative.rect : alternative.elements.value(item.element);
    }
};

void drawArrowHead(QPainter &painter, const QPointF &tip, bool up = false)
{
    const QPolygonF head = up ? QPolygonF{tip, tip + QPointF(-5, 6), tip + QPointF(5, 6)}
                              : QPolygonF{tip, tip + QPointF(-6, -5), tip + QPointF(-6, 5)};
    painter.drawPolygon(head);
}

/// Horizontal line of the diagram, 4 pixels thick.
void drawLine(QPainter &painter, qreal from, qreal to, qreal y)
{
    painter.drawRect(QRectF(from, y - 2, to - from, 4));
}

void drawConnections(QPainter &painter, const AlternativeLayout &row, bool first)
{
    painter.save();
    painter.setPen(Qt::NoPen);
    painter.setBrush(color::Stroke);
    const qreal y = row.rect.top() + LineOffset;
    if (first) {
        drawLine(painter, row.rect.left() - Indent, row.rect.right() + 40, y);
        drawArrowHead(painter, {row.rect.right() + 44, y});
    } else {
        const qreal previous = y - RowHeight - RowSpacing;
        painter.drawRect(QRectF(row.rect.left() - 2, previous, 4, y + 2 - previous));
        painter.drawRect(QRectF(row.rect.right() - 2, previous + 6, 4, y + 2 - previous - 6));
        drawLine(painter, row.rect.left(), row.rect.right(), y);
        drawArrowHead(painter, {row.rect.right(), previous + 2}, true);
    }
    for (const QRectF &element : row.elements)
        drawArrowHead(painter, {element.left(), y});
    painter.restore();
}

void drawElement(QPainter &painter, const QRectF &rect, const Symbol &symbol, bool typedTerminals, bool selected)
{
    painter.setPen(QPen(selected ? QColor(Qt::red) : color::Stroke, 1));
    painter.setBrush(symbol.nonterminal ? NonterminalColor : TerminalColor);
    const QRectF box = rect.adjusted(0.5, 0.5, -0.5, -0.5);
    if (symbol.nonterminal)
        painter.drawRect(box);
    else
        painter.drawRoundedRect(box, 10, 10);
    painter.setPen(QColor(0x21, 0x21, 0x21));
    painter.setFont(!symbol.nonterminal && typedTerminals ? typedTerminalFont() : baseFont(16, true));
    painter.drawText(rect, Qt::AlignCenter | Qt::TextSingleLine, symbol.name);
}

void drawRules(QPainter &painter, const QList<Rule> &rules, const Layout &layout, bool typedTerminals,
               const RuleSelection &selection = {})
{
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::TextAntialiasing);
    for (int r = 0; r < rules.size(); ++r) {
        const RuleLayout &box = layout.rules[r];
        painter.fillRect(box.rect.translated(1.5, 1.5), QColor(0, 0, 0, 45));
        painter.setPen(QPen(selection.rule == r ? QColor(Qt::red) : color::Stroke, 1));
        painter.setBrush(RuleColor);
        painter.drawRect(box.rect.adjusted(0.5, 0.5, -0.5, -0.5));
        painter.setPen(QColor(0x21, 0x21, 0x21));
        painter.setFont(baseFont(16, true));
        painter.drawText(box.name.adjusted(2, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine,
                         rules[r].name);
        for (int a = 0; a < box.alternatives.size(); ++a) {
            if (selection.rule == r && selection.alternative == a)
                painter.fillRect(box.alternatives[a].rect, QColor(255, 255, 255, 128));
        }
        for (int a = int(box.alternatives.size()) - 1; a >= 0; --a)
            drawConnections(painter, box.alternatives[a], a == 0);
        for (int a = 0; a < box.alternatives.size(); ++a)
            for (int e = 0; e < box.alternatives[a].elements.size(); ++e)
                drawElement(painter, box.alternatives[a].elements[e], rules[r].alternatives[a].symbols[e],
                            typedTerminals, selection == RuleSelection{r, a, e});
    }
}

/// Trims a typed terminal; blanks become non breaking spaces as in parsed grammars.
QString normalisedTerminal(QString name)
{
    name.replace(NoBreakSpace, QLatin1Char(' '));
    if (name != QLatin1String(" "))
        name = name.trimmed();
    if (name.isEmpty())
        name = QStringLiteral(" ");
    return name.replace(QLatin1Char(' '), NoBreakSpace);
}

} // namespace

// --- model ----------------------------------------------------------------------------------------

struct RuleDiagram::Private {
    Options options;
    QList<Rule> rules;
    QStringList terminals;
    RuleSelection selection;
    Layout layout;
    Canvas *canvas = nullptr;
    AddPanel *panel = nullptr;

    bool exists(const RuleSelection &item) const
    {
        return item.rule >= 0 && item.rule < rules.size()
            && (item.alternative < 0
                || (item.alternative < rules[item.rule].alternatives.size()
                    && item.element < rules[item.rule].alternatives[item.alternative].symbols.size()));
    }
    Alternative &alternative(const RuleSelection &item)
    {
        return rules[item.rule].alternatives[item.alternative];
    }
    int indexOfRule(const QString &name) const
    {
        for (const auto [i, rule] : std::views::enumerate(rules))
            if (rule.name == name)
                return i;
        return -1;
    }
    /// Renames all uses of a symbol; a null name removes them.
    void replaceSymbol(const Symbol &symbol, const QString &name)
    {
        for (Rule &rule : rules) {
            for (Alternative &alternative : rule.alternatives) {
                if (name.isNull())
                    alternative.symbols.removeAll(symbol);
                for (Symbol &used : alternative.symbols)
                    if (used == symbol)
                        used.name = name;
            }
        }
    }
};

// --- panel offering elements ------------------------------------------------------------------------

class RuleDiagram::AddPanel : public QFrame {
public:
    explicit AddPanel(RuleDiagram *diagram) : QFrame(diagram->viewport()), m_diagram(diagram)
    {
        setObjectName(QStringLiteral("addPanel"));
        setStyleSheet(QStringLiteral("#addPanel { background: white; }"));
        setAttribute(Qt::WA_StyledBackground);
        auto *shadow = new QGraphicsDropShadowEffect(this);
        shadow->setBlurRadius(10);
        shadow->setOffset(0, 2);
        shadow->setColor(QColor(0, 0, 0, 90));
        setGraphicsEffect(shadow);
        hide();
    }

    void open(const QPoint &position)
    {
        m_position = position;
        rebuild();
        show();
        raise();
    }

    /// Shows the current terminals and rules; the panel stays open while elements are added.
    void rebuild()
    {
        m_items.clear();
        for (QWidget *child : findChildren<QWidget *>(Qt::FindDirectChildrenOnly)) {
            child->hide();
            child->deleteLater();
        }
        const Private &d = *m_diagram->d;
        const int available = std::max(200, std::min(500, m_diagram->viewport()->width() - 16));
        constexpr int margin = 10;

        auto *title = new QLabel(T("TDIAG.ADDELEMENTRHS").toUpper(), this);
        title->setStyleSheet(QStringLiteral("font-size: 11px; color: rgba(0,0,0,0.54);"));
        title->move(margin, 8);
        title->show();

        int x = margin, y = 30, right = title->sizeHint().width() + 50;
        const auto place = [&](const Symbol &symbol) {
            const QFontMetrics metrics(baseFont(16, true));
            const QSize size(std::max(metrics.horizontalAdvance(symbol.name) + 24, 36), int(ElementHeight));
            if (x > margin && x + size.width() + margin > available) {
                x = margin;
                y += size.height() + 8;
            }
            m_items.append({QRect(QPoint(x, y), size), symbol});
            x += size.width() + 8;
            right = std::max(right, x + margin);
        };
        for (const QString &name : d.terminals)
            place({name, false});
        for (const Rule &rule : d.rules)
            place({rule.name, true});
        if (!m_items.isEmpty())
            y += int(ElementHeight) + 6;

        x = margin;
        const auto addButton = [&](const QString &key, auto action) {
            QPushButton *button = textButton(QStringLiteral("+ ") + T(key), false, this);
            button->setFocusPolicy(Qt::NoFocus);
            button->adjustSize();
            button->move(x, y);
            button->show();
            connect(button, &QPushButton::clicked, this, action);
            x += button->width();
            right = std::max(right, x + margin);
        };
        if (d.options.createTerminal)
            addButton(d.options.newTerminalKey, [this] { addNewTerminal(); });
        addButton(d.options.newRuleKey, [this] { addNewRule(); });

        const int height = y + 44;
        setFixedSize(std::max(right, 180), height);
        QToolButton *close = iconButton(fa::Times, QString(), this);
        close->setIconSize({14, 14});
        close->setFixedSize(24, 24);
        close->move(width() - 28, 4);
        close->show();
        connect(close, &QToolButton::clicked, this, &QWidget::hide);

        const QSize area = m_diagram->viewport()->size();
        move(std::clamp(m_position.x(), 0, std::max(0, area.width() - width() - 8)),
             std::clamp(m_position.y(), 0, std::max(0, area.height() - height - 8)));
        update();
    }

protected:
    void paintEvent(QPaintEvent *event) override
    {
        QFrame::paintEvent(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        for (const auto &[rect, symbol] : m_items)
            drawElement(painter, rect, symbol, false, false);
    }
    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() != Qt::LeftButton)
            return;
        for (const auto &[rect, symbol] : m_items) {
            if (rect.contains(event->pos())) {
                const Symbol chosen = symbol; // adding rebuilds the list
                m_diagram->commitEditing();
                m_diagram->addElement(m_diagram->selection(), chosen);
                return;
            }
        }
        m_dragStart = event->pos();
    }
    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (!(event->buttons() & Qt::LeftButton) || m_dragStart.isNull())
            return;
        const QPoint limit(parentWidget()->width() - 40, parentWidget()->height() - 30);
        const QPoint target = mapToParent(event->pos()) - m_dragStart;
        m_position = {std::clamp(target.x(), 40 - width(), limit.x()), std::clamp(target.y(), 0, limit.y())};
        move(m_position);
    }
    void mouseReleaseEvent(QMouseEvent *) override { m_dragStart = {}; }

private:
    void addNewTerminal()
    {
        m_diagram->commitEditing();
        const RuleSelection target = m_diagram->selection();
        if (target.alternative < 0)
            return;
        const QString name = m_diagram->d->options.createTerminal();
        if (!name.isEmpty())
            m_diagram->addElement(target, {name, false});
    }
    void addNewRule()
    {
        m_diagram->commitEditing();
        const RuleSelection target = m_diagram->selection();
        if (target.alternative < 0)
            return;
        // like in the original the new rule stays selected, so it can be filled next
        Private &d = *m_diagram->d;
        d.alternative(target).symbols.append({m_diagram->nextRuleName(), true});
        m_diagram->addRule();
    }

    RuleDiagram *m_diagram;
    QPoint m_position;
    QPoint m_dragStart;
    QList<QPair<QRect, Symbol>> m_items;
};

// --- canvas -----------------------------------------------------------------------------------------

class RuleDiagram::Canvas : public QWidget {
public:
    explicit Canvas(RuleDiagram *diagram) : m_diagram(diagram), d(*diagram->d)
    {
        setMouseTracking(true);
        setFocusPolicy(Qt::ClickFocus);
        m_editor = new QLineEdit(this);
        m_editor->setObjectName(QStringLiteral("nameEditor"));
        m_editor->setStyleSheet(QStringLiteral("background: white; border: none; padding: 0 2px;"));
        m_editor->hide();
        m_renameTimer.setSingleShot(true);
        m_renameTimer.setInterval(RenameDelay);
        connect(&m_renameTimer, &QTimer::timeout, this, [this] { applyName(false); });
        connect(m_editor, &QLineEdit::textEdited, this, [this] { m_renameTimer.start(); });
        connect(m_editor, &QLineEdit::editingFinished, this, &Canvas::finishEditing);
    }

    void relayout()
    {
        d.layout = Layout(d.rules, d.options.editableTerminals);
        const QSize content = d.layout.size.toSize() + QSize(0, int(BottomSpace));
        resize(content.expandedTo(m_diagram->viewport()->size()));
        if (m_edited.rule >= 0)
            placeEditor();
        update();
    }

    void edit(const RuleSelection &item)
    {
        finishEditing();
        const bool terminal = item.element >= 0;
        m_edited = item;
        // names must not break the textual notation; blanks are allowed in quoted terminals only
        static const QRegularExpression ruleName(QStringLiteral("[^\\s|]*"));
        m_editor->setValidator(terminal ? nullptr : new QRegularExpressionValidator(ruleName, m_editor));
        m_editor->setFont(terminal ? typedTerminalFont() : baseFont(16, true));
        m_editor->setStyleSheet(QStringLiteral("background: white; border: none; padding: 0 2px; font: %1;")
                                    .arg(terminal ? QStringLiteral("20px Consolas, monospace")
                                                  : QStringLiteral("bold 16px Roboto, 'Segoe UI'")));
        m_editor->setAlignment(terminal ? Qt::AlignCenter : Qt::AlignLeft);
        m_editor->setText(currentName().replace(NoBreakSpace, QLatin1Char(' ')));
        placeEditor();
        m_editor->show();
        m_editor->setFocus();
        m_editor->selectAll();
    }

    void finishEditing()
    {
        if (m_edited.rule < 0)
            return;
        applyName(true);
        m_edited = {};
        m_editor->hide();
        update();
    }

    void cancelEditing()
    {
        m_renameTimer.stop();
        m_edited = {};
        m_editor->hide();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.fillRect(rect(), color::Background);
        drawRules(painter, d.rules, d.layout, d.options.editableTerminals, d.selection);
        drawControls(painter);
        if (m_dragging)
            drawDropTarget(painter);
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() != Qt::LeftButton)
            return;
        finishEditing();
        m_pressed = event->pos();
        m_grabbed = grabAt(event->position());
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        m_mouse = event->position();
        if (!(event->buttons() & Qt::LeftButton)) {
            const bool overControl = controlAt(m_mouse) != Control::None;
            const RuleSelection grab = grabAt(m_mouse);
            setCursor(overControl ? Qt::PointingHandCursor : grab.rule >= 0 ? Qt::OpenHandCursor : Qt::ArrowCursor);
            return;
        }
        if (!m_dragging && m_grabbed.rule >= 0
            && (event->pos() - m_pressed).manhattanLength() >= QApplication::startDragDistance())
            startDrag();
        if (m_dragging) {
            m_target = dropPosition(m_mouse);
            m_diagram->ensureVisible(event->pos().x(), event->pos().y(), 30, 30);
            update();
        }
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        if (event->button() != Qt::LeftButton)
            return;
        if (m_dragging) {
            m_dragging = false;
            unsetCursor();
            m_diagram->moveItem(m_grabbed, m_target);
            update();
            return;
        }
        click(event->position());
    }

    void keyPressEvent(QKeyEvent *event) override
    {
        if (event->key() == Qt::Key_Escape && m_dragging) {
            m_dragging = false;
            m_grabbed = {};
            unsetCursor();
            update();
        } else if (event->key() == Qt::Key_Escape && m_edited.rule >= 0) {
            finishEditing();
        } else if (event->key() == Qt::Key_Delete) {
            m_diagram->removeSelected();
        } else if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
            setFocus(); // passed on by the name editor; must not close a surrounding dialog
        } else {
            QWidget::keyPressEvent(event);
        }
    }

private:
    enum class Control { None, DeleteRule, DeleteAlternative, DeleteElement, AddAlternative, AddElement };

    QRectF controlRect(Control control) const
    {
        const RuleSelection &s = d.selection;
        if (s.rule < 0)
            return {};
        const QRectF rule = d.layout.rectOf({s.rule});
        switch (control) {
        case Control::DeleteRule:
            return {rule.right() - 38, rule.top() + 3, 36, 32};
        case Control::AddAlternative: {
            const qreal width = QFontMetricsF(baseFont(11, true)).horizontalAdvance(addAlternativeText()) + 16;
            return {rule.left() + 8, rule.bottom() - 18, width, 20};
        }
        default: break;
        }
        if (s.alternative < 0)
            return {};
        const AlternativeLayout &row = d.layout.rules[s.rule].alternatives[s.alternative];
        if (control == Control::DeleteAlternative)
            return {row.rect.right() + 2, row.rect.top() - 7, 22, 25};
        if (control == Control::AddElement)
            return {row.bubbleX(), row.rect.top() + LineOffset - BubbleSize / 2, BubbleSize, BubbleSize};
        if (control == Control::DeleteElement && s.element >= 0) {
            const QRectF element = row.elements[s.element];
            return {element.right() - 15, element.top() - 3, 18, 18};
        }
        return {};
    }

    static QString addAlternativeText() { return QStringLiteral("+ ") + T("TDIAG.ADDRHS").toUpper(); }

    Control controlAt(const QPointF &position) const
    {
        for (Control control : {Control::DeleteElement, Control::DeleteAlternative, Control::DeleteRule,
                                Control::AddElement, Control::AddAlternative})
            if (controlRect(control).contains(position))
                return control;
        return Control::None;
    }

    void drawControls(QPainter &painter)
    {
        const auto drawGlyph = [&painter](const QRectF &rect, char16_t glyph, int size, const QColor &glyphColor) {
            if (rect.isEmpty())
                return;
            painter.setPen(glyphColor);
            painter.setFont(iconFont(size));
            painter.drawText(rect, Qt::AlignCenter, QString(QChar(glyph)));
        };
        const QColor dark(0x21, 0x21, 0x21);
        const QRectF bubble = controlRect(Control::AddElement);
        if (!bubble.isEmpty() && !m_dragging) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(BubbleColor);
            painter.drawRoundedRect(bubble, 3, 3);
            drawGlyph(bubble, fa::Plus, 14, color::PrimaryLight);
        }
        drawGlyph(controlRect(Control::DeleteRule), TrashGlyph, 18, dark);
        drawGlyph(controlRect(Control::DeleteAlternative), TrashGlyph, 14, dark);
        drawGlyph(controlRect(Control::DeleteElement), TrashGlyph, 12, dark);
        const QRectF add = controlRect(Control::AddAlternative);
        if (!add.isEmpty()) {
            painter.setPen(color::PrimaryDark);
            painter.setFont(baseFont(11, true));
            painter.drawText(add, Qt::AlignCenter, addAlternativeText());
        }
    }

    /// Innermost item at a position.
    RuleSelection itemAt(const QPointF &position) const
    {
        for (const auto [r, rule] : std::views::enumerate(std::as_const(d.layout.rules))) {
            if (!rule.rect.contains(position))
                continue;
            for (const auto [a, alternative] : std::views::enumerate(rule.alternatives)) {
                if (!alternative.rect.contains(position))
                    continue;
                for (const auto [e, element] : std::views::enumerate(alternative.elements))
                    if (element.contains(position))
                        return {int(r), int(a), int(e)};
                return {int(r), int(a)};
            }
            return {int(r)};
        }
        return {};
    }

    /// Item that can be dragged from a position: elements anywhere, the others at their handle.
    RuleSelection grabAt(const QPointF &position) const
    {
        const RuleSelection item = itemAt(position);
        if (item.element >= 0 || item.rule < 0)
            return item;
        const QRectF rect = d.layout.rectOf(item);
        const qreal handle = item.alternative >= 0 ? rect.height() / 2 : RuleGripHeight;
        return position.y() < rect.top() + handle ? item : RuleSelection();
    }

    void click(const QPointF &position)
    {
        switch (controlAt(position)) {
        case Control::DeleteElement: m_diagram->removeSelected(); return;
        case Control::DeleteAlternative:
            d.selection.element = -1;
            m_diagram->removeSelected();
            return;
        case Control::DeleteRule:
            d.selection = {d.selection.rule};
            m_diagram->removeSelected();
            return;
        case Control::AddAlternative: m_diagram->addAlternative(d.selection.rule); return;
        case Control::AddElement: {
            const QPoint inViewport = mapTo(m_diagram->viewport(), position.toPoint());
            m_diagram->showAddPanel(inViewport + QPoint(20, 20));
            return;
        }
        case Control::None: break;
        }
        const RuleSelection item = itemAt(position);
        m_diagram->setSelection(item);
        if (item.rule < 0) {
            d.panel->hide();
        } else if (item.alternative < 0 && d.layout.rules[item.rule].name.contains(position)) {
            edit(item);
        } else if (item.element >= 0 && d.options.editableTerminals && !d.alternative(item).symbols[item.element].nonterminal) {
            edit(item);
        }
    }

    // --- drag & drop ---

    void startDrag()
    {
        d.panel->hide();
        const QRectF source = d.layout.rectOf(m_grabbed);
        m_ghost = QPixmap(source.size().toSize() * devicePixelRatioF());
        m_ghost.setDevicePixelRatio(devicePixelRatioF());
        m_ghost.fill(Qt::transparent);
        QPainter painter(&m_ghost);
        painter.translate(-source.topLeft());
        drawRules(painter, d.rules, d.layout, d.options.editableTerminals);
        m_ghostOffset = QPointF(m_pressed) - source.topLeft();
        m_dragging = true;
        setCursor(Qt::ClosedHandCursor);
        setFocus();
    }

    int nearestRule(qreal y) const
    {
        int nearest = 0;
        for (int r = 1; r < d.layout.rules.size(); ++r)
            if (y > d.layout.rules[r].rect.top() - RuleSpacing / 2)
                nearest = r;
        return nearest;
    }

    RuleSelection dropPosition(const QPointF &position) const
    {
        if (m_grabbed.alternative < 0) {
            int index = 0;
            while (index < d.layout.rules.size() && d.layout.rules[index].rect.center().y() < position.y())
                ++index;
            return {index};
        }
        const int rule = nearestRule(position.y());
        const QList<AlternativeLayout> &rows = d.layout.rules[rule].alternatives;
        if (m_grabbed.element < 0) {
            int index = 0;
            while (index < rows.size() && rows[index].rect.center().y() < position.y())
                ++index;
            return {rule, index};
        }
        int row = 0;
        while (row + 1 < rows.size() && position.y() > rows[row].rect.bottom())
            ++row;
        int index = 0;
        while (index < rows[row].elements.size() && rows[row].elements[index].center().x() < position.x())
            ++index;
        return {rule, row, index};
    }

    void drawDropTarget(QPainter &painter)
    {
        QRectF marker;
        if (m_target.element >= 0) {
            const AlternativeLayout &row = d.layout.rules[m_target.rule].alternatives[m_target.alternative];
            const qreal x = m_target.element < row.elements.size() ? row.elements[m_target.element].left() - 14
                                                                   : row.bubbleX() + 4;
            marker = {x, row.rect.top() + 2, 4, RowHeight - 6};
        } else if (m_target.alternative >= 0) {
            const RuleLayout &rule = d.layout.rules[m_target.rule];
            const bool last = m_target.alternative >= rule.alternatives.size();
            const QRectF row = last ? rule.alternatives.last().rect : rule.alternatives[m_target.alternative].rect;
            marker = {row.left(), last ? row.bottom() : row.top() - 4, row.width(), 4};
        } else {
            const bool last = m_target.rule >= d.layout.rules.size();
            const QRectF rule = last ? d.layout.rules.last().rect : d.layout.rules[m_target.rule].rect;
            marker = {rule.left(), last ? rule.bottom() + 8 : rule.top() - 12, rule.width(), 4};
        }
        painter.fillRect(marker, color::Primary);
        painter.setOpacity(0.7);
        painter.drawPixmap(m_mouse - m_ghostOffset, m_ghost);
        painter.setOpacity(1);
    }

    // --- inline editing ---

    QString currentName() const
    {
        return m_edited.element >= 0 ? d.alternative(m_edited).symbols[m_edited.element].name
                                     : d.rules[m_edited.rule].name;
    }

    void placeEditor()
    {
        if (!d.exists(m_edited)) {
            cancelEditing();
            return;
        }
        const QRectF area = m_edited.element >= 0 ? d.layout.rectOf(m_edited).adjusted(5, 7, -5, -7)
                                                  : d.layout.rules[m_edited.rule].name;
        m_editor->setGeometry(area.toRect());
    }

    /// Unfinished names are only applied if they cannot be confused with another symbol.
    void applyName(bool finished)
    {
        m_renameTimer.stop();
        QString name = m_editor->text();
        if (m_edited.element >= 0) {
            name = normalisedTerminal(name);
            QString &current = d.alternative(m_edited).symbols[m_edited.element].name;
            if (name == current)
                return;
            current = name;
            m_diagram->changed();
        } else if (!name.isEmpty() && name != currentName() && (finished || d.indexOfRule(name) < 0)) {
            m_diagram->renameRule(m_edited.rule, name);
        }
    }

    RuleDiagram *m_diagram;
    Private &d;
    QLineEdit *m_editor;
    QTimer m_renameTimer;
    RuleSelection m_edited;

    QPoint m_pressed;
    QPointF m_mouse;
    RuleSelection m_grabbed;
    RuleSelection m_target;
    bool m_dragging = false;
    QPixmap m_ghost;
    QPointF m_ghostOffset;
};

// --- RuleDiagram ------------------------------------------------------------------------------------

RuleDiagram::RuleDiagram(const Options &options, QWidget *parent) : QScrollArea(parent), d(new Private)
{
    d->options = options;
    setFrameShape(QFrame::NoFrame);
    d->canvas = new Canvas(this);
    setWidget(d->canvas);
    d->panel = new AddPanel(this);
    d->canvas->relayout();
}

RuleDiagram::~RuleDiagram()
{
    delete takeWidget(); // it refers to d
}

const QList<Rule> &RuleDiagram::rules() const { return d->rules; }

void RuleDiagram::setRules(const QList<Rule> &rules)
{
    d->canvas->cancelEditing();
    d->rules = rules;
    for (Rule &rule : d->rules)
        if (rule.alternatives.isEmpty())
            rule.alternatives.append(Alternative());
    d->canvas->relayout();
    if (!d->exists(d->selection)) {
        setSelection({});
        d->panel->hide();
    }
    if (d->panel->isVisible())
        d->panel->rebuild();
}

void RuleDiagram::setTerminals(const QStringList &names)
{
    if (names == d->terminals)
        return;
    d->terminals = names;
    if (d->panel->isVisible())
        d->panel->rebuild();
}

RuleSelection RuleDiagram::selection() const { return d->selection; }

void RuleDiagram::setSelection(const RuleSelection &selection)
{
    const RuleSelection valid = d->exists(selection) ? selection : RuleSelection();
    if (valid == d->selection)
        return;
    d->selection = valid;
    d->canvas->update();
    emit selectionChanged(valid);
}

QString RuleDiagram::selectedAlternativeText() const
{
    if (d->selection.alternative < 0)
        return {};
    QStringList names;
    for (const Symbol &symbol : d->alternative(d->selection).symbols)
        names.append(symbol.name);
    return d->rules[d->selection.rule].name + QStringLiteral(" -> ")
        + (names.isEmpty() ? QStringLiteral("ε") : names.join(QLatin1Char(' ')));
}

void RuleDiagram::changed()
{
    d->canvas->relayout();
    if (d->panel->isVisible())
        d->panel->rebuild();
    emit edited();
}

void RuleDiagram::setAction(const RuleSelection &alternative, const QString &action)
{
    if (alternative.alternative < 0 || !d->exists(alternative) || d->alternative(alternative).action == action)
        return;
    d->alternative(alternative).action = action;
    emit edited();
}

QString RuleDiagram::nextRuleName() const
{
    int number = 1;
    while (d->indexOfRule(d->options.rulePrefix + QString::number(number)) >= 0)
        ++number;
    return d->options.rulePrefix + QString::number(number);
}

QString RuleDiagram::addRule()
{
    commitEditing();
    const QString name = nextRuleName();
    d->rules.append(Rule{name, {Alternative()}});
    const int index = int(d->rules.size()) - 1;
    changed();
    setSelection({index, 0});
    const QRectF area = d->layout.rectOf({index});
    ensureVisible(0, int(area.bottom()), 0, 20);
    d->canvas->edit({index});
    return name;
}

void RuleDiagram::addAlternative(int rule)
{
    if (rule < 0 || rule >= d->rules.size())
        return;
    commitEditing();
    d->rules[rule].alternatives.append(Alternative());
    changed();
    setSelection({rule, int(d->rules[rule].alternatives.size()) - 1});
}

void RuleDiagram::addElement(const RuleSelection &alternative, const Symbol &symbol)
{
    if (alternative.alternative < 0 || !d->exists({alternative.rule, alternative.alternative}))
        return;
    QList<Symbol> &symbols = d->alternative(alternative).symbols;
    symbols.append(symbol);
    const RuleSelection added{alternative.rule, alternative.alternative, int(symbols.size()) - 1};
    changed();
    setSelection(added);
}

void RuleDiagram::removeSelected()
{
    d->canvas->cancelEditing();
    const RuleSelection item = d->selection;
    if (item.rule < 0)
        return;
    RuleSelection next;
    if (item.element >= 0) {
        d->alternative(item).symbols.removeAt(item.element);
        next = {item.rule, item.alternative};
    } else if (item.alternative >= 0) {
        QList<Alternative> &alternatives = d->rules[item.rule].alternatives;
        alternatives.removeAt(item.alternative);
        if (alternatives.isEmpty())
            alternatives.append(Alternative());
        next = {item.rule};
    } else {
        const QString name = d->rules.takeAt(item.rule).name;
        d->replaceSymbol({name, true}, QString());
        d->panel->hide();
    }
    d->selection = next;
    changed();
    emit selectionChanged(next);
}

void RuleDiagram::renameRule(int rule, const QString &name)
{
    if (rule < 0 || rule >= d->rules.size() || name.isEmpty() || d->rules[rule].name == name)
        return;
    const QString oldName = std::exchange(d->rules[rule].name, name);
    d->replaceSymbol({oldName, true}, name);
    changed();
}

void RuleDiagram::replaceTerminal(const QString &name, const QString &newName)
{
    const RuleSelection before = d->selection;
    d->replaceSymbol({name, false}, newName);
    if (!d->exists(before))
        setSelection({before.rule, before.alternative});
    changed();
}

void RuleDiagram::moveItem(const RuleSelection &from, const RuleSelection &to)
{
    if (!d->exists(from) || from.rule < 0)
        return;
    commitEditing();
    RuleSelection moved = to;
    // removing the item first shifts positions behind it in the same list
    if (from.element >= 0) {
        if (to.element < 0 || !d->exists({to.rule, to.alternative}))
            return;
        if (from.rule == to.rule && from.alternative == to.alternative && to.element > from.element)
            --moved.element;
        const Symbol symbol = d->alternative(from).symbols.takeAt(from.element);
        d->alternative(to).symbols.insert(moved.element, symbol);
    } else if (from.alternative >= 0) {
        if (to.alternative < 0 || !d->exists({to.rule}))
            return;
        if (from.rule == to.rule && to.alternative > from.alternative)
            --moved.alternative;
        QList<Alternative> &source = d->rules[from.rule].alternatives;
        const Alternative alternative = source.takeAt(from.alternative);
        d->rules[to.rule].alternatives.insert(moved.alternative, alternative);
        if (source.isEmpty())
            source.append(Alternative());
        moved.element = -1;
    } else {
        if (to.rule < 0)
            return;
        if (to.rule > from.rule)
            --moved.rule;
        d->rules.move(from.rule, moved.rule);
        moved = {moved.rule};
    }
    if (moved == from)
        return;
    changed();
    setSelection(moved);
}

void RuleDiagram::commitEditing() { d->canvas->finishEditing(); }

void RuleDiagram::showAddPanel(const QPoint &position) { d->panel->open(position); }

void RuleDiagram::retranslate()
{
    d->canvas->update();
    if (d->panel->isVisible())
        d->panel->rebuild();
}

QRectF RuleDiagram::rectOf(const RuleSelection &item) const { return d->layout.rectOf(item); }

void RuleDiagram::resizeEvent(QResizeEvent *event)
{
    QScrollArea::resizeEvent(event);
    d->canvas->relayout();
}

QSizeF RuleDiagram::sizeOf(const QList<Rule> &rules, bool editableTerminals)
{
    return Layout(rules, editableTerminals).size;
}

void RuleDiagram::paintRules(QPainter &painter, const QList<Rule> &rules, bool editableTerminals)
{
    drawRules(painter, rules, Layout(rules, editableTerminals), editableTerminals);
}

QImage RuleDiagram::toImage(const QList<Rule> &rules, bool editableTerminals, qreal scale)
{
    const Layout layout(rules, editableTerminals);
    QImage image((layout.size * scale).toSize().expandedTo({1, 1}), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::white);
    QPainter painter(&image);
    painter.scale(scale, scale);
    drawRules(painter, rules, layout, editableTerminals);
    return image;
}

} // namespace flaci::gui
