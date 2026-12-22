#include "themepicker.h"
#include "appicon.h"
#include "core/i18n.h"
#include "gui/chalk.h"
#include "gui/theme.h"

#include <QButtonGroup>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QToolButton>

namespace flaci::gui {

namespace {

constexpr QSize PreviewSize(196, 142);
constexpr int PictureHeight = 104;
constexpr int IconChoiceSize = 62, IconsPerRow = 6;
constexpr std::pair<ThemeMode, const char *> Modes[] = {
    {ThemeMode::System, "THEMESYSTEM"}, {ThemeMode::Light, "THEMELIGHT"}, {ThemeMode::Dark, "THEMEDARK"}};

const char *nameKey(ColorTheme theme)
{
    switch (theme) {
    case ColorTheme::Chalkboard: return "THEMECHALKBOARD";
    case ColorTheme::Blueprint: return "THEMEBLUEPRINT";
    case ColorTheme::Arcade: return "THEMEARCADE";
    case ColorTheme::Classic: return "THEMECLASSIC";
    }
    return "";
}

/// A small window in the colours of the theme: header with cells and an automaton.
class Preview : public QToolButton {
public:
    explicit Preview(ColorTheme theme) : m_theme(theme)
    {
        setCheckable(true);
        setFixedSize(PreviewSize);
        setCursor(Qt::PointingHandCursor);
        setObjectName(QStringLiteral("theme%1").arg(int(theme)));
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QRectF picture(4, 4, width() - 8, PictureHeight);
        {
            const PreviewColors colors(m_theme); // everything below is drawn as in the theme
            QPainterPath shape;
            shape.addRoundedRect(picture, 9, 9);
            painter.save();
            painter.setClipPath(shape);
            paintPicture(painter, picture);
            painter.restore();
        }
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(isChecked() ? color::Accent() : underMouse() || hasFocus() ? color::Weak() : color::BorderStrong(),
                            isChecked() ? 4 : 2));
        painter.drawRoundedRect(picture, 9, 9);
        painter.setPen(color::Text());
        painter.setFont(bodyFont(14, isChecked()));
        painter.drawText(QRectF(0, PictureHeight + 8, width(), 24), Qt::AlignCenter, text());
    }

private:
    static void paintPicture(QPainter &painter, const QRectF &area)
    {
        painter.fillRect(area, color::Background());
        painter.save();
        painter.translate(area.topLeft());
        paintGrid(painter, QRectF(0, 22, area.width(), area.height() - 22), 14);
        painter.fillRect(QRectF(0, 0, area.width(), 22), color::Header());
        const ThemeColor *chalks[] = {&color::Languages, &color::RegExp, &color::Grammars, &color::Automata};
        painter.setPen(Qt::NoPen);
        for (int i = 0; i < 4; ++i) {
            painter.setBrush(chalks[i]->dark());
            painter.drawRoundedRect(QRectF(10 + i * 26, 8, 18, 6), 3, 3);
        }
        painter.setBrush(Qt::NoBrush);
        const QPointF start(48, 64), end(138, 64);
        const auto circle = [&painter](const QPointF &centre, double radius, const QColor &chalk, uint seed) {
            QPainterPath path;
            path.addEllipse(centre, radius, radius);
            painter.setPen(chalkPen(chalk, 2.2));
            drawHandDrawn(painter, handDrawn(path, seed, 1));
        };
        circle(start, 17, color::Stroke(), 1);
        circle(end, 19, color::Automata(), 2);
        circle(end, 14, color::Automata(), 3);
        QPainterPath line(start + QPointF(17, 0));
        line.lineTo(end - QPointF(26, 0));
        painter.setPen(chalkPen(color::Accent(), 2.6));
        drawHandDrawn(painter, handDrawn(line, 4, 1.2));
        painter.setPen(Qt::NoPen);
        painter.setBrush(color::Accent());
        const QPointF tip = end - QPointF(20, 0);
        painter.drawPolygon(QPolygonF({tip, tip + QPointF(-10, -5), tip + QPointF(-10, 5)}));
        painter.setPen(color::Text());
        painter.setFont(displayFont(16));
        painter.drawText(QRectF(start - QPointF(17, 17), QSizeF(34, 34)), Qt::AlignCenter, QStringLiteral("A"));
        painter.setPen(color::Automata());
        painter.drawText(QRectF(end - QPointF(17, 17), QSizeF(34, 34)), Qt::AlignCenter, QStringLiteral("δ"));
        painter.restore();
    }

    ColorTheme m_theme;
};

/// One of the icons of the program.
class IconChoice : public QToolButton {
public:
    explicit IconChoice(int index)
    {
        setCheckable(true);
        setFixedSize(IconChoiceSize, IconChoiceSize);
        setCursor(Qt::PointingHandCursor);
        setIcon(appIcon(index));
        setObjectName(QStringLiteral("icon%1").arg(index));
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        icon().paint(&painter, rect().adjusted(7, 7, -7, -7));
        if (!isChecked() && !underMouse() && !hasFocus())
            return;
        painter.setPen(QPen(isChecked() ? color::Accent() : color::Weak(), isChecked() ? 3 : 2));
        painter.drawRoundedRect(QRectF(rect()).adjusted(3, 3, -3, -3), 14, 14);
    }
};

} // namespace

ThemePicker::ThemePicker(QWidget *parent) : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 12, 12, 10);
    layout->setSpacing(10);
    auto *grid = new QGridLayout;
    grid->setSpacing(8);
    m_themes = new QButtonGroup(this);
    for (ColorTheme theme : AllColorThemes) {
        auto *preview = new Preview(theme);
        const int place = int(m_themes->buttons().size());
        m_themes->addButton(preview, int(theme));
        grid->addWidget(preview, place / 2, place % 2);
    }
    layout->addLayout(grid);
    auto *row = new QHBoxLayout;
    row->setSpacing(6);
    m_modes = new QButtonGroup(this);
    for (const auto &[mode, key] : Modes) {
        auto *button = new QToolButton;
        button->setObjectName(QStringLiteral("mode%1").arg(int(mode)));
        button->setCheckable(true);
        button->setCursor(Qt::PointingHandCursor);
        button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        // with its own text colour, otherwise it has the white one of the header around the menu
        setThemedStyle(button, QStringLiteral("QToolButton { padding: 7px; background: @SurfaceDim; color: @Text; font-weight: normal; }"
                                             "QToolButton:hover, QToolButton:focus { background: @SurfaceHover; }"
                                             "QToolButton:checked { background: @Fill; color: white; font-weight: bold; }"));
        m_modes->addButton(button, int(mode));
        row->addWidget(button, 1);
    }
    layout->addLayout(row);
    m_iconTitle = new QLabel;
    setThemedStyle(m_iconTitle, QStringLiteral("color: @Caption; font-size: 13px; font-weight: normal;"));
    auto *divider = new QHBoxLayout; // a line with the title in its middle
    divider->setContentsMargins(0, 6, 0, 0);
    divider->setSpacing(12);
    divider->addWidget(m_iconTitle);
    for (int place : {0, 2}) {
        auto *line = new QWidget;
        line->setAttribute(Qt::WA_StyledBackground);
        line->setFixedHeight(1);
        setThemedStyle(line, QStringLiteral("background: @BorderStrong;"));
        divider->insertWidget(place, line, 1);
    }
    layout->addLayout(divider);
    auto *icons = new QGridLayout;
    icons->setSpacing(4);
    m_icons = new QButtonGroup(this);
    for (int i = 0; i < int(std::size(AppIcons)); ++i) {
        auto *choice = new IconChoice(i);
        m_icons->addButton(choice, i);
        icons->addWidget(choice, i / IconsPerRow, i % IconsPerRow, Qt::AlignCenter);
    }
    layout->addLayout(icons);
    connect(m_icons, &QButtonGroup::idClicked, this, &setAppIcon);
    connect(m_themes, &QButtonGroup::idClicked, this, [](int id) { setColorTheme(ColorTheme(id)); });
    connect(m_modes, &QButtonGroup::idClicked, this, [](int id) { setThemeMode(ThemeMode(id)); });
    connect(&ThemeNotifier::instance(), &ThemeNotifier::changed, this, &ThemePicker::showCurrent);
    showCurrent();
    retranslate();
}

void ThemePicker::showCurrent()
{
    m_themes->button(int(colorTheme()))->setChecked(true);
    m_modes->button(int(currentThemeMode()))->setChecked(true);
    m_icons->button(currentAppIcon())->setChecked(true);
    update();
}

void ThemePicker::retranslate()
{
    for (ColorTheme theme : AllColorThemes)
        m_themes->button(int(theme))->setText(T(QString::fromLatin1(nameKey(theme))));
    for (const auto &[mode, key] : Modes)
        m_modes->button(int(mode))->setText(T(QString::fromLatin1(key)));
    m_iconTitle->setText(T("ICON"));
    for (int i = 0; i < int(std::size(AppIcons)); ++i)
        m_icons->button(i)->setToolTip(T(QString::fromLatin1(AppIcons[i].title)));
}

} // namespace flaci::gui
