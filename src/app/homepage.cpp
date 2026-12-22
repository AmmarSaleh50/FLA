#include "homepage.h"
#include "core/i18n.h"
#include "gui/chalk.h"
#include "moduleicons.h"

#include <QKeyEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolButton>
#include <QVariantAnimation>
#include <cmath>

namespace flaci::gui {

namespace {

// Everything is placed on a sheet of this size, which is scaled to fit the page.
constexpr QSizeF Sheet(1200, 720);
constexpr double MinimumScale = 0.55, MaximumScale = 1.7;
constexpr double Radius = 47;
constexpr double InnerRadius = 40; ///< second circle of accepting states
constexpr double StartRadius = 40;
constexpr QPointF Start(196, 452);
constexpr double Pad = 6; ///< around the circle of a state
constexpr double ArrowLength = 17, ArrowWidth = 14;
constexpr int DrawDuration = 650;
constexpr int TokenDuration = 1100;

struct Place {
    ModuleId module;
    QPointF centre;
    double textWidth;
    double bend; ///< of the transition, upwards, relative to its length
    const char *text;
};
constexpr Place Places[] = {
    {ModuleId::Languages, {590, 84}, 330, 0.09, "HOMELANGUAGES"},
    {ModuleId::RegExp, {866, 214}, 266, 0.13, "HOMEREGEXP"},
    {ModuleId::Grammars, {590, 350}, 330, -0.03, "HOMEGRAMMARS"},
    {ModuleId::Automata, {866, 486}, 266, -0.09, "HOMEAUTOMATA"},
    {ModuleId::Compilers, {590, 622}, 330, -0.09, "HOMECOMPILERS"},
};
constexpr int Count = int(std::size(Places));

QPolygonF circle(double radius, uint seed)
{
    QPainterPath path;
    path.addEllipse(QPointF(), radius, radius);
    return handDrawn(path, seed, 1.3);
}

/// A state with its name; the page draws the transitions.
class StateButton : public QToolButton {
public:
    StateButton(const Place &place, uint seed, QWidget *parent)
        : QToolButton(parent), m_place(place), m_seed(seed)
    {
        setCursor(Qt::PointingHandCursor);
    }
    void createLines() ///< they depend on the theme
    {
        m_outer = circle(Radius, m_seed);
        m_inner = circle(InnerRadius, m_seed + 50);
    }
    void setScale(double scale, const QPointF &origin)
    {
        m_scale = scale;
        const QPointF corner = m_place.centre - QPointF(Radius + Pad, Radius + Pad);
        setGeometry(QRectF(origin + corner * scale, QSizeF(2 * (Radius + Pad) + m_place.textWidth, 2 * (Radius + Pad)) * scale)
                        .toAlignedRect());
    }
    void setProgress(double progress)
    {
        m_progress = progress;
        update();
    }
    bool isActive() const { return underMouse() || hasFocus(); }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
        painter.scale(m_scale, m_scale);
        painter.translate(Radius + Pad, Radius + Pad);
        const QColor chalk = moduleColor(m_place.module)();
        const bool active = isActive();
        if (active) {
            QColor fill = chalk;
            fill.setAlpha(isDarkTheme() ? 60 : 36);
            painter.setPen(Qt::NoPen);
            painter.setBrush(fill);
            painter.drawEllipse(QPointF(), Radius, Radius);
            painter.setBrush(Qt::NoBrush);
        }
        QPen pen = chalkPen(chalk, active ? 4 : 3);
        if (m_place.module == ModuleId::Compilers) // leaves the program
            pen.setDashPattern({3, 2.4});
        painter.setPen(pen);
        drawHandDrawn(painter, m_outer, m_progress);
        if (m_place.module != ModuleId::Compilers) {
            painter.setPen(chalkPen(chalk, 2));
            drawHandDrawn(painter, m_inner, m_progress);
        }
        painter.setOpacity(m_progress);
        painter.setPen(chalk);
        const QString symbol = moduleSymbol(m_place.module);
        painter.setFont(monoFont(symbol.size() > 3 ? 18 : symbol.size() > 1 ? 24 : 32));
        painter.drawText(QRectF(-Radius, -Radius, 2 * Radius, 2 * Radius), Qt::AlignCenter, symbol);

        const double left = Radius + 16, width = m_place.textWidth - 12;
        painter.setPen(color::Text());
        painter.setFont(displayFont(20));
        const QRectF name(left, -Radius, width, Radius - 2);
        painter.drawText(name, Qt::AlignLeft | Qt::AlignBottom | Qt::TextWordWrap, text());
        painter.setPen(color::CaptionStrong());
        painter.setFont(bodyFont(14));
        painter.drawText(QRectF(left, 3, width, Radius), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
                         T(QString::fromLatin1(m_place.text)));
    }

private:
    const Place &m_place;
    uint m_seed;
    QPolygonF m_outer, m_inner;
    double m_scale = 1;
    double m_progress = 1;
};

class HomePage : public Module {
public:
    explicit HomePage(QWidget *parent) : Module(parent)
    {
        setFocusPolicy(Qt::StrongFocus);
        for (int i = 0; i < Count; ++i) {
            const ModuleId id = Places[i].module;
            auto *button = new StateButton(Places[i], uint(i) + 1, this);
            button->installEventFilter(this);
            connect(button, &QToolButton::clicked, this, [id] { Navigator::instance().open(id); });
            m_states.append(button);
        }
        m_draw.setStartValue(0.0);
        m_draw.setEndValue(1.0);
        m_draw.setDuration(DrawDuration);
        connect(&m_draw, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
            setProgress(value.toDouble());
        });
        m_token.setStartValue(0.0);
        m_token.setEndValue(1.0);
        m_token.setDuration(TokenDuration);
        m_token.setLoopCount(-1);
        connect(&m_token, &QVariantAnimation::valueChanged, this, qOverload<>(&QWidget::update));
        HomePage::retranslate();
    }

    void activate() override { setFocus(); }
    void retranslate() override
    {
        createLines();
        for (int i = 0; i < Count; ++i) {
            m_states[i]->setText(moduleTitle(Places[i].module));
            m_states[i]->setAccessibleDescription(T(QString::fromLatin1(Places[i].text)));
        }
        m_states.last()->setToolTip(CompilersWebsite);
        update();
    }

protected:
    void keyPressEvent(QKeyEvent *event) override
    {
        const bool plain = !(event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier));
        const qsizetype index = event->text().isEmpty() || !plain ? -1 : T("HOMEKEYS").indexOf(event->text().toLower());
        if (index >= 0 && index < m_states.size())
            m_states[index]->click();
        else
            Module::keyPressEvent(event);
    }

    bool eventFilter(QObject *object, QEvent *event) override
    {
        switch (event->type()) {
        case QEvent::Enter:
        case QEvent::Leave:
        case QEvent::FocusIn:
        case QEvent::FocusOut:
            QMetaObject::invokeMethod(this, [this] { updateActive(); }, Qt::QueuedConnection);
            break;
        default: break;
        }
        return Module::eventFilter(object, event);
    }

    void showEvent(QShowEvent *event) override
    {
        Module::showEvent(event);
        if (m_drawn)
            return;
        m_drawn = true;
        if (animationsEnabled())
            m_draw.start();
    }
    void hideEvent(QHideEvent *event) override
    {
        m_token.stop();
        Module::hideEvent(event);
    }

    void resizeEvent(QResizeEvent *event) override
    {
        Module::resizeEvent(event);
        m_scale = std::clamp(std::min(width() / Sheet.width(), height() / Sheet.height()), MinimumScale, MaximumScale);
        m_origin = {std::max(0.0, (width() - Sheet.width() * m_scale) / 2),
                    std::max(0.0, (height() - Sheet.height() * m_scale) / 2)};
        for (StateButton *state : std::as_const(m_states))
            state->setScale(m_scale, m_origin);
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
        paintGrid(painter, rect(), 24 * m_scale);
        painter.translate(m_origin);
        painter.scale(m_scale, m_scale);
        paintTitle(painter);
        paintStart(painter);
        for (int i = 0; i < Count; ++i)
            paintTransition(painter, i);
    }

private:
    struct Transition {
        QPolygonF line;
        QPolygonF arrow;
        QPointF label;
    };

    /// Leaves the start state towards the state and arrives a little bent.
    static Transition transition(int index)
    {
        const QPointF target = Places[index].centre;
        const QPointF way = target - Start;
        const double length = std::hypot(way.x(), way.y());
        const QPointF direction = way / length;
        const QPointF normal(direction.y(), -direction.x()); // upwards
        const QPointF control = Start + way / 2 + normal * Places[index].bend * length;
        const auto towards = [](const QPointF &from, const QPointF &to, double distance) {
            const QPointF d = to - from;
            return from + d * distance / std::hypot(d.x(), d.y());
        };
        const QPointF first = towards(Start, control, StartRadius);
        const QPointF tip = towards(target, control, Radius + 3);
        const QPointF base = towards(target, control, Radius + 3 + ArrowLength);
        QPainterPath path(first);
        path.quadTo(control, base);
        const QPointF along = (tip - base) / ArrowLength;
        const QPointF side = QPointF(-along.y(), along.x()) * ArrowWidth / 2;
        return {handDrawn(path, uint(index) + 11, 2), {tip, base + side, base - side}, path.pointAtPercent(0.5)};
    }

    void createLines()
    {
        m_transitions.clear();
        for (int i = 0; i < Count; ++i) {
            m_transitions.append(transition(i));
            m_states[i]->createLines();
        }
        m_start = circle(StartRadius, 99);
        QPainterPath arrow(Start - QPointF(StartRadius + 92, 0));
        arrow.lineTo(Start - QPointF(StartRadius + ArrowLength - 3, 0));
        m_startArrow = handDrawn(arrow, 21, 1.2);
    }

    void setProgress(double progress)
    {
        m_progress = progress;
        for (StateButton *state : std::as_const(m_states))
            state->setProgress(std::clamp((progress - 0.45) / 0.55, 0.0, 1.0));
        update();
    }

    void updateActive()
    {
        m_active = -1;
        for (int i = 0; i < Count; ++i)
            if (m_states[i]->hasFocus() && m_active < 0)
                m_active = i;
        for (int i = 0; i < Count; ++i)
            if (m_states[i]->underMouse())
                m_active = i;
        if (m_active >= 0 && isVisible() && animationsEnabled())
            m_token.start();
        else
            m_token.stop();
        update();
    }

    /// In one colour: coloured initials look like the letters of the transitions.
    static void paintTitle(QPainter &painter)
    {
        painter.setFont(displayFont(50));
        painter.setPen(color::Text());
        double y = 92;
        for (const char *line : {"Formal", "Languages and", "Automata"}) {
            painter.drawText(QPointF(52, y), QString::fromLatin1(line));
            y += 54;
        }
    }

    void paintStart(QPainter &painter) const
    {
        const QColor stroke = color::Stroke();
        painter.setPen(chalkPen(stroke, 3));
        drawHandDrawn(painter, m_startArrow);
        const QPointF tip = Start - QPointF(StartRadius + 2, 0);
        painter.setPen(Qt::NoPen);
        painter.setBrush(chalkPen(stroke, 1).brush());
        painter.drawPolygon(QPolygonF({tip, tip + QPointF(-ArrowLength, -ArrowWidth / 2),
                                       tip + QPointF(-ArrowLength, ArrowWidth / 2)}));
        painter.setBrush(Qt::NoBrush);
        painter.save();
        painter.translate(Start);
        painter.setPen(chalkPen(stroke, 3));
        drawHandDrawn(painter, m_start);
        painter.restore();
        painter.setPen(stroke);
        painter.setFont(monoFont(28));
        painter.drawText(QRectF(Start.x() - StartRadius, Start.y() - StartRadius, 2 * StartRadius, 2 * StartRadius),
                         Qt::AlignCenter, moduleSymbol(ModuleId::Home));
        painter.setPen(color::CaptionStrong());
        painter.setFont(bodyFont(15));
        painter.drawText(QRectF(52, Start.y() + StartRadius + 34, 270, 80), Qt::AlignLeft | Qt::TextWordWrap,
                         T("HOMEHINT"));
    }

    void paintTransition(QPainter &painter, int index) const
    {
        const Transition &transition = m_transitions[index];
        const bool active = index == m_active;
        const QColor chalk = active ? moduleColor(Places[index].module)() : color::Stroke();
        QPen pen = chalkPen(chalk, active ? 4 : 2.6);
        painter.setPen(pen);
        const double drawn = std::clamp(m_progress / 0.7, 0.0, 1.0);
        drawHandDrawn(painter, transition.line, drawn);
        if (drawn < 1)
            return;
        painter.setPen(Qt::NoPen);
        painter.setBrush(pen.brush());
        painter.drawPolygon(transition.arrow);
        if (active && m_token.state() == QAbstractAnimation::Running) {
            const auto point = qsizetype(m_token.currentValue().toDouble() * double(transition.line.size() - 1));
            painter.setBrush(color::Accent());
            painter.setPen(QPen(color::Background(), 2));
            painter.drawEllipse(transition.line[point], 8, 8);
        }
        // the key to press
        const QRectF key(transition.label - QPointF(16, 16), QSizeF(32, 32));
        painter.setPen(QPen(chalk, 2));
        painter.setBrush(active ? color::SurfaceHover() : color::Surface());
        painter.drawRoundedRect(key, 7, 7);
        painter.setBrush(Qt::NoBrush);
        painter.setPen(color::Text());
        painter.setFont(monoFont(19));
        // capitals as on a keyboard, a small l looks like a 1
        painter.drawText(key.adjusted(0, -1, 0, -1), Qt::AlignCenter, T("HOMEKEYS").mid(index, 1).toUpper());
    }

    QList<StateButton *> m_states;
    QList<Transition> m_transitions;
    QPolygonF m_start, m_startArrow;
    QVariantAnimation m_draw, m_token;
    double m_scale = 1;
    double m_progress = 1;
    QPointF m_origin;
    int m_active = -1;
    bool m_drawn = false;
};

} // namespace

Module *createHomePage(QWidget *parent) { return new HomePage(parent); }

} // namespace flaci::gui
