#include "moduleicons.h"
#include "core/i18n.h"
#include "gui/theme.h"

#include <QIconEngine>
#include <QPainter>
#include <QPainterPath>

namespace flaci::gui {

namespace {

/// Draws in an 80x80 coordinate system.
class ModuleIconEngine : public QIconEngine {
public:
    explicit ModuleIconEngine(ModuleId module) : m_module(module) {}
    QIconEngine *clone() const override { return new ModuleIconEngine(m_module); }
    QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override
    {
        QPixmap pixmap(size);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        paint(&painter, QRect(QPoint(), size), mode, state);
        return pixmap;
    }
    void paint(QPainter *p, const QRect &rect, QIcon::Mode, QIcon::State) override
    {
        p->save();
        p->setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
        const double side = std::min(rect.width(), rect.height());
        p->translate(rect.center().x() + 0.5 - side / 2, rect.center().y() + 0.5 - side / 2);
        p->scale(side / 80, side / 80);
        const QPen pen(color::Text(), 2);
        p->setPen(pen);
        const auto text = [p](const QRectF &r, const QString &s, int size, bool bold = false, bool mono = false) {
            QFont font(mono ? QStringLiteral("Consolas") : QStringLiteral("Segoe UI"));
            font.setPixelSize(size);
            font.setBold(bold);
            p->setFont(font);
            p->drawText(r, Qt::AlignCenter, s);
        };
        switch (m_module) {
        case ModuleId::Home:
            p->setFont(iconFont(52));
            p->drawText(QRectF(0, 0, 80, 80), Qt::AlignCenter, QString(QChar(fa::Home)));
            break;
        case ModuleId::Languages:
            for (int i = 0; i < 3; ++i) {
                const QRectF box(3 + i * 26, 27, 22, 26);
                p->setBrush(color::SurfaceRaised());
                p->drawRoundedRect(box, 4, 4);
                text(box, QString(QChar(u'a' + i)), 18);
            }
            break;
        case ModuleId::RegExp:
            text(QRectF(0, 0, 80, 80), QStringLiteral("[ab]+"), 28, true);
            break;
        case ModuleId::Grammars:
            // derivation tree over a b c
            p->setPen(QPen(pen.color(), 3));
            p->drawLine(QPointF(40, 14), QPointF(24, 34));
            p->drawLine(QPointF(40, 14), QPointF(56, 34));
            p->drawLine(QPointF(24, 34), QPointF(14, 52));
            p->drawLine(QPointF(24, 34), QPointF(38, 52));
            p->drawLine(QPointF(56, 34), QPointF(64, 52));
            p->setBrush(color::SurfaceRaised());
            for (const QPointF &c : {QPointF(40, 14), QPointF(24, 34), QPointF(56, 34)})
                p->drawEllipse(c, 5, 5);
            text(QRectF(4, 52, 20, 20), QStringLiteral("a"), 18);
            text(QRectF(28, 52, 20, 20), QStringLiteral("b"), 18);
            text(QRectF(54, 52, 20, 20), QStringLiteral("c"), 18);
            break;
        case ModuleId::Automata:
            p->setBrush(color::SurfaceRaised());
            p->drawEllipse(QPointF(40, 40), 29, 29);
            p->drawEllipse(QPointF(40, 40), 22, 22);
            text(QRectF(20, 24, 32, 28), QStringLiteral("q"), 22);
            text(QRectF(38, 34, 18, 20), QStringLiteral("0"), 13);
            break;
        case ModuleId::Compilers:
            p->setBrush(color::SurfaceRaised());
            p->drawPolygon(QPolygonF({{8, 16}, {72, 16}, {72, 42}, {53, 42}, {53, 68}, {27, 68}, {27, 42}, {8, 42}}));
            text(QRectF(10, 16, 18, 26), QStringLiteral("I"), 18, false, true);
            text(QRectF(28, 15, 24, 26), QStringLiteral("→"), 20);
            text(QRectF(52, 16, 18, 26), QStringLiteral("O"), 18, false, true);
            text(QRectF(28, 42, 24, 26), QStringLiteral("M"), 18, false, true);
            break;
        }
        p->restore();
    }

private:
    ModuleId m_module;
};

/// A disc with eight rays or a crescent.
class SkyEngine : public QIconEngine {
public:
    explicit SkyEngine(bool sun) : m_sun(sun) {}
    QIconEngine *clone() const override { return new SkyEngine(m_sun); }
    QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override
    {
        QPixmap pixmap(size);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        paint(&painter, QRect(QPoint(), size), mode, state);
        return pixmap;
    }
    void paint(QPainter *p, const QRect &rect, QIcon::Mode, QIcon::State) override
    {
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->translate(QRectF(rect).center());
        const double unit = std::min(rect.width(), rect.height()) / 20.0;
        p->scale(unit, unit);
        p->setPen(Qt::NoPen);
        p->setBrush(Qt::white);
        if (m_sun) {
            p->drawEllipse(QPointF(), 4.2, 4.2);
            p->setPen(QPen(Qt::white, 1.8, Qt::SolidLine, Qt::RoundCap));
            for (int ray = 0; ray < 8; ++ray) {
                p->drawLine(QPointF(0, 6.8), QPointF(0, 8.8));
                p->rotate(45);
            }
        } else {
            QPainterPath disc, shadow;
            disc.addEllipse(QPointF(), 8, 8);
            shadow.addEllipse(QPointF(4, -3.4), 6.8, 6.8);
            p->drawPath(disc.subtracted(shadow));
        }
        p->restore();
    }

private:
    bool m_sun;
};

} // namespace

QIcon sunIcon() { return QIcon(new SkyEngine(true)); }
QIcon moonIcon() { return QIcon(new SkyEngine(false)); }

QIcon moduleIcon(ModuleId module) { return QIcon(new ModuleIconEngine(module)); }

QString moduleTitle(ModuleId module)
{
    switch (module) {
    case ModuleId::Home: return T("HOME");
    case ModuleId::Languages: return T("MODULELANGUAGES");
    case ModuleId::RegExp: return T("MODULEREGEXPEDIT");
    case ModuleId::Grammars: return T("MODULEKFGEDIT");
    case ModuleId::Automata: return T("MODULEAUTOEDIT");
    case ModuleId::Compilers: return T("MODULETDIAG") + QStringLiteral(" ↗"); // leaves the program
    }
    return {};
}

} // namespace flaci::gui
