#include "wordview.h"
#include "gui/theme.h"

#include <QMouseEvent>
#include <QPainter>

namespace flaci::automata {

namespace {
constexpr int Padding = 2;
constexpr int Spacing = 3;
}

WordView::WordView(QWidget *parent) : QWidget(parent)
{
    QSizePolicy policy(QSizePolicy::Expanding, QSizePolicy::Minimum);
    policy.setHeightForWidth(true);
    setSizePolicy(policy);
    setMouseTracking(true);
    setCursor(Qt::PointingHandCursor);
}

void WordView::setWord(const QStringList &word)
{
    if (m_word == word)
        return;
    m_word = word;
    m_hovered = -1;
    updateGeometry();
    update();
}

QList<QRect> WordView::layoutSymbols(int width) const
{
    const QFontMetrics metrics = fontMetrics();
    const int height = metrics.height() + 2;
    QList<QRect> rects;
    int x = 0;
    int y = 0;
    for (const QString &symbol : m_word) {
        const int symbolWidth = std::max(metrics.horizontalAdvance(symbol), 4) + 2 * Padding;
        if (x > 0 && x + symbolWidth > width) {
            x = 0;
            y += height;
        }
        rects.append({x, y, symbolWidth, height});
        x += symbolWidth + Spacing;
    }
    return rects;
}

int WordView::heightForWidth(int width) const
{
    const QList<QRect> rects = layoutSymbols(width);
    return rects.isEmpty() ? fontMetrics().height() + 2 : rects.last().bottom() + 1;
}

QSize WordView::sizeHint() const { return {60, heightForWidth(std::max(width(), 60))}; }

int WordView::indexAt(const QPoint &position) const
{
    const QList<QRect> rects = layoutSymbols(width());
    for (int i = 0; i < rects.size(); ++i)
        if (rects[i].contains(position))
            return i;
    return -1;
}

void WordView::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    const QList<QRect> rects = layoutSymbols(width());
    for (int i = 0; i < rects.size(); ++i) {
        if (i == m_hovered)
            painter.fillRect(rects[i], gui::color::Hover());
        painter.drawText(rects[i], Qt::AlignCenter, m_word[i]);
    }
}

void WordView::mouseMoveEvent(QMouseEvent *event)
{
    m_hovered = indexAt(event->position().toPoint());
    update();
}

void WordView::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && rect().contains(event->position().toPoint()))
        emit clicked(indexAt(event->position().toPoint()));
}

void WordView::leaveEvent(QEvent *)
{
    m_hovered = -1;
    update();
}

} // namespace flaci::automata
