#include "simulationviews.h"
#include "core/i18n.h"
#include "gui/theme.h"
#include "painter.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScrollBar>

namespace flaci::automata {

namespace {

constexpr int HeadWidth = 50; ///< name and play button of a machine
constexpr int IndexHeight = 24;
constexpr int StateSize = 50;
constexpr int LineHeight = 22;
constexpr int RowGap = 12;
constexpr int ButtonHeight = 30;
constexpr int BlockHeight = 32;

const QColor AcceptColor(0, 255, 0, 51);
const QColor RejectColor(255, 0, 0, 51);
const gui::ThemeColor PanelColor = gui::color::SurfaceRaised.faded(204, 230);
const gui::ThemeColor BlockBorder = gui::color::BorderStrong;
const gui::ThemeColor CurrentColor = gui::color::Play.faded(230, 235);
const gui::ThemeColor OutputColor = gui::color::TapeOutput;
const gui::ThemeColor StepColor = gui::color::CaptionStrong;

void drawBox(QPainter &painter, const QRect &rect, const QColor &fill)
{
    painter.setPen(gui::color::BorderStrong());
    painter.setBrush(fill);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.drawRoundedRect(QRectF(rect).adjusted(0.5, 0.5, -0.5, -0.5), 5, 5);
}

QFont indexFont()
{
    QFont font = canvasFont(0.8);
    font.setBold(true);
    return font;
}

QString tapeText(const Configuration &c) { return QStringLiteral("... %1 ...").arg(c.stack.join(QString())); }

} // namespace

// --- TraceView --------------------------------------------------------------------------------------

TraceView::TraceView(const AutomatonDocument *document, SimulationPlayer *player, QWidget *parent)
    : QAbstractScrollArea(parent), m_document(document), m_player(player)
{
    setFrameShape(QFrame::NoFrame);
    viewport()->setMouseTracking(true);
    connect(player, &SimulationPlayer::simulated, this, [this] {
        rebuild();
        horizontalScrollBar()->setValue(0);
        verticalScrollBar()->setValue(0);
    });
    connect(player, &SimulationPlayer::updated, this, [this] {
        // keep the played machine visible
        if (m_player->isRunning() && m_player->step() == 0 && m_player->trace() < m_rows.size())
            verticalScrollBar()->setValue(m_rows[m_player->trace()].top);
        viewport()->update();
    });
    rebuild();
}

int TraceView::textWidth(const Configuration &c) const
{
    const QFontMetrics metrics(canvasFont());
    constexpr int Padding = 6;
    if (m_document->type() == AutomatonType::TM)
        return metrics.horizontalAdvance(tapeText(c)) + Padding + 4; // the current cell is bold
    int width = std::max(metrics.horizontalAdvance(c.input.join(QString())),
                         metrics.horizontalAdvance(c.stack.join(QString())) + 2);
    for (const QString &symbol : c.output)
        width = std::max(width, metrics.horizontalAdvance(symbol));
    return width + Padding;
}

void TraceView::rebuild()
{
    m_rows.clear();
    m_extent = {};
    const AutomatonType type = m_document->type();
    int top = 0;
    for (const Trace &trace : m_player->result().traces) {
        Row row;
        row.top = top;
        int left = HeadWidth;
        qsizetype outputs = 0;
        for (const Configuration &c : trace.items) {
            row.lefts.append(left);
            left += std::max(StateSize, textWidth(c)) + 4;
            outputs = std::max(outputs, c.output.size());
        }
        row.lefts.append(left);
        const int lines = isPushdown(type) ? 2 : 1 + int(outputs);
        row.height = IndexHeight + StateSize + lines * LineHeight + RowGap;
        top += row.height;
        m_extent = m_extent.expandedTo({left, top});
        m_rows.append(row);
    }
    updateScrollBars();
    viewport()->update();
}

void TraceView::updateScrollBars()
{
    const QSize view = viewport()->size();
    horizontalScrollBar()->setRange(0, m_extent.width() - view.width());
    horizontalScrollBar()->setPageStep(view.width());
    horizontalScrollBar()->setSingleStep(StateSize);
    verticalScrollBar()->setRange(0, m_extent.height() - view.height());
    verticalScrollBar()->setPageStep(view.height());
    verticalScrollBar()->setSingleStep(20);
}

void TraceView::resizeEvent(QResizeEvent *) { updateScrollBars(); }

void TraceView::paintEvent(QPaintEvent *)
{
    QPainter painter(viewport());
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillRect(viewport()->rect(), gui::color::Surface());
    const QRect view = viewport()->rect().translated(horizontalScrollBar()->value(), verticalScrollBar()->value());
    painter.translate(-view.topLeft());
    const QList<Trace> &traces = m_player->result().traces;
    for (int i = 0; i < m_rows.size(); ++i) {
        const Row &row = m_rows[i];
        if (row.top + row.height < view.top() || row.top > view.bottom())
            continue;
        const QColor colour = traces[i].accept ? AcceptColor : RejectColor;
        drawBox(painter, {0, row.top, HeadWidth, IndexHeight}, colour);
        painter.setFont(indexFont());
        painter.setPen(gui::color::Stroke());
        painter.drawText(QRect(4, row.top, HeadWidth, IndexHeight), Qt::AlignVCenter,
                         QStringLiteral("K%1").arg(i + 1));
        const QRect button(0, row.top + IndexHeight + 7, 32, ButtonHeight);
        painter.setPen(Qt::NoPen);
        painter.setBrush(gui::color::Fill());
        painter.drawRoundedRect(button, 3, 3);
        gui::icon(gui::fa::Play, Qt::white).paint(&painter, button.adjusted(8, 7, -8, -7));

        for (int step = 0; step < traces[i].items.size(); ++step) {
            const QRect rect(row.lefts[step], row.top, row.lefts[step + 1] - row.lefts[step], row.height - RowGap);
            if (rect.intersects(view))
                paintConfiguration(painter, traces[i], step, rect, i == m_player->trace() && step == m_player->step());
        }
        painter.fillRect(view.left(), row.top + row.height - 7, view.width(), 2, gui::color::Divider());
    }
}

void TraceView::paintConfiguration(QPainter &painter, const Trace &trace, int step, const QRect &rect,
                                   bool current) const
{
    const Configuration &c = trace.items[step];
    const AutomatonType type = m_document->type();
    drawBox(painter, {rect.left(), rect.top(), rect.width(), IndexHeight}, trace.accept ? AcceptColor : RejectColor);
    painter.setFont(indexFont());
    painter.setPen(StepColor());
    painter.drawText(QRect(rect.left(), rect.top(), rect.width(), IndexHeight), Qt::AlignCenter,
                     QString::number(step));
    if (const State *state = m_document->automaton().stateById(c.state))
        paintState(painter, *state, type,
                   QPointF(rect.left() + rect.width() / 2.0, rect.top() + IndexHeight + StateSize / 2.0), 20, 17,
                   current ? gui::color::Play() : gui::color::SurfaceRaised());

    QRect line(rect.left(), rect.top() + IndexHeight + StateSize, rect.width(), LineHeight);
    const auto addLine = [&](const QColor &fill) {
        const QRect box = line;
        drawBox(painter, box, fill);
        painter.setPen(gui::color::Stroke());
        line.translate(0, LineHeight);
        return box.adjusted(3, 0, -3, 0);
    };
    QFont font = canvasFont();
    painter.setFont(font);
    if (!c.stack.isEmpty() || isPushdown(type)) {
        const QRect box = addLine(gui::color::Divider());
        const bool tape = type == AutomatonType::TM;
        const QString prefix = tape ? QStringLiteral("... ") : QString();
        const QFontMetrics metrics(font);
        const int width = metrics.horizontalAdvance(tape ? tapeText(c) : c.stack.join(QString()));
        int x = box.center().x() - width / 2;
        const auto write = [&](const QString &text) {
            painter.drawText(QRect(x, box.top(), 1000, box.height()), Qt::AlignVCenter, text);
            x += QFontMetrics(painter.font()).horizontalAdvance(text);
        };
        write(prefix);
        for (int i = 0; i < c.stack.size(); ++i) {
            font.setBold(i == c.pointer);
            painter.setFont(font);
            painter.setPen(tape && i == c.lastPointer ? gui::color::Success() : gui::color::Stroke());
            write(c.stack[i]);
        }
        font.setBold(false);
        painter.setFont(font);
        painter.setPen(gui::color::Stroke());
        if (tape)
            write(QStringLiteral(" ..."));
    }
    if (type != AutomatonType::TM) {
        const QRect box = addLine(gui::color::Divider());
        painter.drawText(box, Qt::AlignCenter, c.input.join(QString()));
    }
    for (const QString &symbol : c.output) {
        const QRect box = addLine(OutputColor());
        painter.drawText(box, Qt::AlignVCenter | Qt::AlignLeft, symbol);
    }
}

TraceView::Hit TraceView::hitTest(const QPoint &position) const
{
    const QPoint point = position + QPoint(horizontalScrollBar()->value(), verticalScrollBar()->value());
    for (int i = 0; i < m_rows.size(); ++i) {
        const Row &row = m_rows[i];
        if (point.y() < row.top || point.y() >= row.top + row.height - RowGap)
            continue;
        if (point.x() < HeadWidth)
            return QRect(0, row.top + IndexHeight + 7, 32, ButtonHeight).contains(point) ? Hit{i, -1} : Hit{};
        for (int step = 0; step + 1 < row.lefts.size(); ++step)
            if (point.x() < row.lefts[step + 1])
                return {i, step};
    }
    return {};
}

void TraceView::mouseMoveEvent(QMouseEvent *event)
{
    if (hitTest(event->position().toPoint()).trace >= 0)
        viewport()->setCursor(Qt::PointingHandCursor);
    else
        viewport()->unsetCursor();
}

void TraceView::mouseReleaseEvent(QMouseEvent *event)
{
    const Hit hit = hitTest(event->position().toPoint());
    if (event->button() == Qt::LeftButton && hit.trace >= 0)
        m_player->play(hit.trace, std::max(0, hit.step));
}

// --- TapeView ---------------------------------------------------------------------------------------

TapeView::TapeView(SimulationPlayer *player, QWidget *parent) : QWidget(parent), m_player(player)
{
    setAttribute(Qt::WA_TransparentForMouseEvents);
    connect(player, &SimulationPlayer::updated, this, qOverload<>(&QWidget::update));
}

void TapeView::paintEvent(QPaintEvent *)
{
    const Configuration *current = m_player->shownConfiguration();
    if (!current)
        return;
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setFont(indexFont());
    const QString title = T("AUTOEDIT.TAPE") + QLatin1Char(':');
    const int titleWidth = painter.fontMetrics().horizontalAdvance(title) + 12;
    const QRect panel = rect().adjusted(0, 24, 0, 0);
    QPainterPath shape;
    shape.addRoundedRect(QRectF(0, 0, titleWidth, 40), 8, 8);
    QPainterPath body;
    body.addRoundedRect(panel, 8, 8);
    painter.fillPath(shape.united(body), PanelColor());
    painter.setPen(gui::color::Stroke());
    painter.drawText(QRect(0, 0, titleWidth, 24), Qt::AlignCenter, title);

    painter.setFont(canvasFont());
    const QRectF cells = QRectF(panel).adjusted(4, 4, -4, -4);
    const qsizetype count = current->stack.size() + 2; // with dots on both sides
    const double width = cells.width() / double(count);
    for (qsizetype i = 0; i < count; ++i) {
        const QRectF cell(cells.left() + width * double(i), cells.top(), width, cells.height());
        const bool dots = i == 0 || i == count - 1;
        if (!dots) {
            painter.setPen(BlockBorder());
            painter.setBrush(i - 1 == current->pointer ? CurrentColor() : PanelColor());
            painter.drawRect(cell);
        }
        painter.setPen(gui::color::Stroke());
        painter.drawText(cell, Qt::AlignCenter, dots ? QStringLiteral("...") : current->stack[i - 1]);
    }
}

// --- StackView --------------------------------------------------------------------------------------

StackView::StackView(const AutomatonDocument *document, SimulationPlayer *player, QWidget *parent)
    : QWidget(parent), m_player(player), m_isOutput(!isPushdown(document->type()))
{
    connect(player, &SimulationPlayer::updated, this, &StackView::updateSize);
    updateSize();
}

QString StackView::title() const
{
    return (m_isOutput ? T("AUTOEDIT.OUTPUT") : T("AUTOEDIT.STACK")) + QLatin1Char(':');
}

QStringList StackView::symbols() const
{
    if (m_collapsed)
        return {};
    const Configuration *current = m_isOutput ? m_player->configuration() : m_player->shownConfiguration();
    if (!current)
        return {};
    return m_isOutput ? current->output : current->stack;
}

void StackView::setMaximumPanelHeight(int height)
{
    m_maximumHeight = height;
    updateSize();
}

void StackView::updateSize()
{
    const int width = QFontMetrics(indexFont()).horizontalAdvance(title()) + 48;
    const int height = 40 + int(symbols().size()) * BlockHeight + (m_collapsed ? 0 : 12);
    resize(width, std::min(height, m_maximumHeight));
    update();
}

void StackView::mousePressEvent(QMouseEvent *event)
{
    if (event->position().y() > 36)
        return;
    m_collapsed = !m_collapsed;
    updateSize();
}

void StackView::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(PanelColor());
    painter.drawRoundedRect(rect(), 8, 8);
    painter.setPen(gui::color::Stroke());
    painter.setFont(indexFont());
    painter.drawText(QRect(8, 4, width() - 16, 32), Qt::AlignVCenter, title());
    constexpr char16_t CaretDown = 0xf0d7;
    constexpr char16_t CaretUp = 0xf0d8;
    gui::icon(m_collapsed ? CaretDown : CaretUp).paint(&painter, QRect(width() - 28, 10, 20, 20));

    painter.setFont(canvasFont());
    const QStringList list = symbols();
    for (int i = 0; i < list.size(); ++i) {
        const QRect block(4, 40 + i * BlockHeight, width() - 8, BlockHeight);
        const bool current = i == (m_isOutput ? list.size() - 1 : 0);
        painter.setPen(BlockBorder());
        painter.setBrush(current ? CurrentColor() : PanelColor());
        painter.drawRect(block);
        painter.setPen(gui::color::Stroke());
        painter.drawText(block.adjusted(4, 0, -4, 0), m_isOutput ? Qt::AlignVCenter | Qt::AlignLeft : Qt::AlignCenter,
                         list[i]);
    }
}

} // namespace flaci::automata
