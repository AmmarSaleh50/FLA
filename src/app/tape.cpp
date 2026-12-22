#include "tape.h"
#include "gui/chalk.h"
#include "moduleicons.h"

#include <QPainter>
#include <QPainterPath>
#include <QToolButton>

namespace flaci::gui {

namespace {

constexpr int CellTop = 10;
constexpr int CellHeight = 52;
constexpr int HomeWidth = 60;
constexpr int SmallWidth = 72;
constexpr int TitlePadding = 26;
constexpr int HeadHeight = 80;
constexpr int HeadMargin = 6; ///< around the cell, space for the frame
constexpr int MoveDuration = 260;
const QColor Line(243, 241, 228, 70);

class Cell : public QToolButton {
public:
    Cell(ModuleId module, QWidget *parent) : QToolButton(parent), m_module(module)
    {
        setCursor(Qt::PointingHandCursor);
        setObjectName(QStringLiteral("cell%1").arg(int(module)));
    }
    void retranslate()
    {
        setText(moduleTitle(m_module));
        setToolTip(text());
    }
    int fullWidth() const
    {
        return m_module == ModuleId::Home
            ? HomeWidth
            : std::max(SmallWidth, QFontMetrics(bodyFont(12)).horizontalAdvance(text()) + TitlePadding);
    }
    int smallWidth() const { return m_module == ModuleId::Home ? HomeWidth : SmallWidth; }
    void setTitled(bool titled) { m_titled = titled; }
    void setCurrent(bool current)
    {
        m_current = current;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        // the header is dark in both themes
        const QColor chalk = moduleColor(m_module).dark();
        if (m_current || underMouse() || hasFocus()) {
            QColor fill = chalk;
            fill.setAlpha(m_current ? 46 : 28);
            painter.fillRect(rect(), fill);
        }
        painter.setPen(Line);
        painter.drawLine(width() - 1, 0, width() - 1, height());
        painter.setPen(chalk);
        if (m_module == ModuleId::Home) {
            painter.setFont(iconFont(22));
            painter.drawText(rect(), Qt::AlignCenter, QString(QChar(fa::Home)));
            return;
        }
        painter.setFont(monoFont(17));
        painter.drawText(m_titled ? QRect(0, 6, width(), 24) : rect(), Qt::AlignCenter, moduleSymbol(m_module));
        if (m_titled) {
            painter.setPen(m_current ? color::Chalk() : QColor(243, 241, 228, 190));
            painter.setFont(bodyFont(12, m_current));
            painter.drawText(QRect(0, 29, width(), 18), Qt::AlignCenter, text());
        }
    }

private:
    ModuleId m_module;
    bool m_titled = true;
    bool m_current = false;
};

Cell *asCell(QToolButton *button) { return static_cast<Cell *>(button); }

} // namespace

/// Yellow frame around a cell with a pointer below, lies above the cells.
class Tape::Head : public QWidget {
public:
    explicit Head(QWidget *parent) : QWidget(parent) { setAttribute(Qt::WA_TransparentForMouseEvents); }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QColor yellow = color::Accent.dark();
        painter.setPen(QPen(yellow, 3));
        painter.drawRoundedRect(QRectF(HeadMargin - 1, CellTop - 2, width() - 2 * HeadMargin + 1, CellHeight + 4), 7, 7);
        painter.setPen(Qt::NoPen);
        painter.setBrush(yellow);
        const double x = width() / 2.0;
        const double y = CellTop + CellHeight + 2;
        painter.drawPolygon(QPolygonF({{x, y}, {x + 10, y + 11}, {x - 10, y + 11}}));
    }
};

Tape::Tape(QWidget *parent) : QWidget(parent)
{
    setFixedHeight(HeadHeight);
    for (ModuleId module : AllModules) {
        auto *cell = new Cell(module, this);
        connect(cell, &QToolButton::clicked, this, [this, module] { emit selected(module); });
        m_cells.insert(module, cell);
    }
    m_head = new Head(this);
    m_move.setDuration(MoveDuration);
    m_move.setEasingCurve(QEasingCurve::InOutCubic);
    connect(&m_move, &QVariantAnimation::valueChanged, this,
            [this](const QVariant &value) { m_head->setGeometry(value.toRect()); });
    asCell(m_cells[m_current])->setCurrent(true);
    retranslate();
}

QSize Tape::minimumSizeHint() const { return {HomeWidth + 5 * SmallWidth + 2 * HeadMargin, HeadHeight}; }

void Tape::setCurrent(ModuleId module)
{
    if (module == m_current)
        return;
    asCell(m_cells[m_current])->setCurrent(false);
    m_current = module;
    asCell(m_cells[m_current])->setCurrent(true);
    const QRect from = m_head->geometry();
    layoutCells();
    const QRect to = m_head->geometry();
    if (isVisible() && animationsEnabled() && from != to) {
        m_head->setGeometry(from);
        m_move.setStartValue(from);
        m_move.setEndValue(to);
        m_move.start();
    }
}

void Tape::retranslate()
{
    for (QToolButton *cell : std::as_const(m_cells))
        asCell(cell)->retranslate();
    layoutCells();
}

/// Titles are left out if there is not enough space, except the current one.
void Tape::layoutCells()
{
    m_move.stop();
    const int available = width() - 2 * HeadMargin;
    int full = 0, small = 0;
    for (QToolButton *cell : std::as_const(m_cells)) {
        full += asCell(cell)->fullWidth();
        small += asCell(cell)->smallWidth();
    }
    const Cell *current = asCell(m_cells[m_current]);
    const bool all = full <= available;
    const bool one = small - current->smallWidth() + current->fullWidth() <= available;
    int x = HeadMargin;
    for (ModuleId module : AllModules) {
        Cell *cell = asCell(m_cells[module]);
        const bool titled = all || (one && module == m_current);
        cell->setTitled(titled);
        cell->setGeometry(x, CellTop, titled ? cell->fullWidth() : cell->smallWidth(), CellHeight);
        x += cell->width();
        cell->update();
    }
    m_end = x;
    m_head->setGeometry(current->x() - HeadMargin, 0, current->width() + 2 * HeadMargin, HeadHeight);
    m_head->raise();
    update();
}

void Tape::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    layoutCells();
}

/// The tape goes on with blank cells that fade out.
void Tape::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    QLinearGradient fade(m_end, 0, std::max(m_end + 1, width()), 0);
    QColor transparent = Line;
    transparent.setAlpha(0);
    fade.setColorAt(0, Line);
    fade.setColorAt(1, transparent);
    painter.setPen(QPen(QBrush(fade), 1));
    painter.drawLine(0, CellTop, width(), CellTop);
    painter.drawLine(0, CellTop + CellHeight, width(), CellTop + CellHeight);
    for (int x = m_end + CellHeight; x < width(); x += CellHeight)
        painter.drawLine(x, CellTop, x, CellTop + CellHeight);
}

} // namespace flaci::gui
