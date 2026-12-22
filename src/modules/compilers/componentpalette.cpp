#include "componentpalette.h"
#include "core/i18n.h"
#include "diagrampainter.h"

#include <QApplication>
#include <QHelpEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QToolTip>

namespace flaci::gui {

using tdiag::Element;
using tdiag::ElementType;

namespace {

constexpr ElementType Types[] = {ElementType::Compiler, ElementType::Interpreter, ElementType::Program,
                                 ElementType::Io, ElementType::Comment};

Element sample(ElementType type)
{
    Element element;
    element.type = type;
    element.input = QStringLiteral("L-In");
    element.output = QStringLiteral("L-Out");
    element.written = QStringLiteral("L");
    element.name = type == ElementType::Io ? T("TDIAG.IOBLOCK")
        : type == ElementType::Comment     ? QStringLiteral("+ ") + T("TDIAG.COMMENT")
                                           : QStringLiteral("P");
    return element;
}

QPoint positionOf(ElementType type)
{
    switch (type) {
    case ElementType::Compiler: return {10, 10};
    case ElementType::Interpreter: return {180, 10};
    case ElementType::Program: return {250, 10};
    case ElementType::Io: return {250, 130};
    case ElementType::Comment: return {10, 130};
    }
    return {};
}

QString toolTipOf(ElementType type)
{
    switch (type) {
    case ElementType::Compiler: return T("TDIAG.COMPONENTCOMPILER");
    case ElementType::Interpreter: return T("TDIAG.COMPONENTINTERPRETER");
    case ElementType::Program: return T("TDIAG.COMPONENTPROGRAM");
    case ElementType::Io: return T("TDIAG.COMPONENTIO");
    case ElementType::Comment: return T("TDIAG.COMMENT");
    }
    return {};
}

} // namespace

ComponentPalette::ComponentPalette(QWidget *parent) : QWidget(parent)
{
    setFixedHeight(190);
    setMouseTracking(true);
}

void ComponentPalette::retranslate() { update(); }

QRect ComponentPalette::componentRect(ElementType type)
{
    return elementRect(sample(type)).toAlignedRect().translated(positionOf(type));
}

std::optional<ElementType> ComponentPalette::componentAt(const QPoint &position) const
{
    for (ElementType type : Types)
        if (elementContains(sample(type), position - positionOf(type)))
            return type;
    return {};
}

void ComponentPalette::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.fillRect(rect(), Qt::white);
    for (ElementType type : Types) {
        painter.save();
        painter.translate(positionOf(type));
        drawElement(painter, sample(type));
        painter.restore();
    }
}

void ComponentPalette::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton)
        m_dragged = componentAt(event->position().toPoint());
    m_moving = false;
}

void ComponentPalette::mouseMoveEvent(QMouseEvent *event)
{
    if (!m_dragged) {
        setCursor(componentAt(event->position().toPoint()) ? Qt::OpenHandCursor : Qt::ArrowCursor);
        return;
    }
    m_moving = true;
    // the component is centred below the mouse
    const QSize size = componentRect(*m_dragged).size();
    emit dragMoved(*m_dragged, event->globalPosition().toPoint() - QPoint(size.width() / 2, size.height() / 2), size);
}

void ComponentPalette::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || !m_dragged)
        return;
    m_dragged.reset();
    if (m_moving)
        emit dragFinished();
}

bool ComponentPalette::event(QEvent *event)
{
    if (event->type() == QEvent::ToolTip) {
        const auto *help = static_cast<QHelpEvent *>(event);
        const auto type = componentAt(help->pos());
        QToolTip::showText(help->globalPos(), type ? toolTipOf(*type) : QString(), this);
        return true;
    }
    return QWidget::event(event);
}

} // namespace flaci::gui
