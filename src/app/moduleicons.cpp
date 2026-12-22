#include "moduleicons.h"
#include "core/i18n.h"
#include "gui/theme.h"

#include <QIconEngine>
#include <QPainter>
#include <QPainterPath>

namespace flaci::gui {

namespace {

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

QString moduleSymbol(ModuleId module)
{
    switch (module) {
    case ModuleId::Home: return QStringLiteral("q₀");
    case ModuleId::Languages: return QStringLiteral("Σ*");
    case ModuleId::RegExp: return QStringLiteral("(a|b)*");
    case ModuleId::Grammars: return QStringLiteral("S→aS");
    case ModuleId::Automata: return QStringLiteral("δ");
    case ModuleId::Compilers: return QStringLiteral("{…}");
    }
    return {};
}

const ThemeColor &moduleColor(ModuleId module)
{
    switch (module) {
    case ModuleId::Languages: return color::Languages;
    case ModuleId::RegExp: return color::RegExp;
    case ModuleId::Grammars: return color::Grammars;
    case ModuleId::Automata: return color::Automata;
    case ModuleId::Compilers: return color::Compilers;
    default: return color::Accent;
    }
}

} // namespace flaci::gui
