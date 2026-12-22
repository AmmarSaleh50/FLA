#include "richtext.h"
#include "theme.h"

#include <QAbstractTextDocumentLayout>
#include <QEvent>
#include <QLabel>
#include <QPainter>
#include <cmath>

namespace flaci::gui {

namespace {
constexpr int CardWidth = 21, CardHeight = 17; ///< padding and border, as QLabel[card="true"] in theme.cpp
constexpr int CardIndent = 3;                  ///< added by QLabel on the left
constexpr int UsualWidth = 400;
} // namespace

RichText::RichText(bool card, QWidget *parent) : QWidget(parent), m_card(card)
{
    QSizePolicy policy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    policy.setHeightForWidth(true);
    setSizePolicy(policy);
    if (card)
        setContentsMargins(CardWidth + CardIndent, CardHeight, CardWidth, CardHeight);
    m_document.setDocumentMargin(0);
}

void RichText::setText(const QString &html)
{
    if (html == m_text)
        return;
    m_text = html;
    textChanged();
}

void RichText::textChanged()
{
    m_heights.clear();
    m_document.setDefaultFont(font());
    m_document.setHtml(m_text);
    if (m_label)
        m_label->setText(m_text);
    setAccessibleName(m_document.toPlainText());
    updateGeometry();
    update();
}

int RichText::heightForWidth(int width) const
{
    ensurePolished(); // the font may change
    const auto known = m_heights.constFind(width);
    if (known != m_heights.cend())
        return *known;
    const QMargins margins = contentsMargins();
    m_document.setTextWidth(std::max(1, width - margins.left() - margins.right()));
    const int height = int(std::ceil(m_document.size().height())) + margins.top() + margins.bottom();
    m_heights.insert(width, height);
    return height;
}

QSize RichText::sizeHint() const { return {UsualWidth, heightForWidth(UsualWidth)}; }

QSize RichText::minimumSizeHint() const { return {0, 0}; }

void RichText::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::FontChange && m_document.defaultFont() != font())
        textChanged();
    QWidget::changeEvent(event);
}

void RichText::enterEvent(QEnterEvent *event)
{
    if (!m_label) {
        m_label = new QLabel(this);
        m_label->setProperty("card", m_card);
        m_label->setTextFormat(Qt::RichText);
        m_label->setWordWrap(true);
        m_label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        m_label->setText(m_text);
        m_label->setGeometry(rect());
        m_label->show();
        update();
    }
    QWidget::enterEvent(event);
}

void RichText::resizeEvent(QResizeEvent *event)
{
    if (m_label)
        m_label->setGeometry(rect());
    QWidget::resizeEvent(event);
}

void RichText::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    if (m_card) {
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(color::Border(), 2));
        painter.setBrush(color::Surface());
        painter.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 12, 12);
    }
    if (m_label) // shows the text
        return;
    const QRect area = contentsRect();
    m_document.setTextWidth(area.width());
    const int space = area.height() - int(std::ceil(m_document.size().height()));
    painter.translate(area.left(), area.top() + std::max(0, space / 2));
    QAbstractTextDocumentLayout::PaintContext context;
    context.palette = palette();
    context.palette.setColor(QPalette::Text, palette().color(QPalette::WindowText));
    m_document.documentLayout()->draw(&painter, context);
}

} // namespace flaci::gui
