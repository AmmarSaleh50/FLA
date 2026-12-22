#include "theme.h"
#include "core/storage.h"

#include <QApplication>
#include <QFontDatabase>
#include <QGraphicsDropShadowEffect>
#include <QIconEngine>
#include <QPainter>
#include <QPalette>
#include <QPushButton>
#include <QRegularExpression>
#include <QStyleHints>
#include <QToolButton>
#include <utility>

namespace flaci::gui {

namespace {

QString &iconFamily()
{
    static QString family;
    return family;
}

/// Draws a glyph of the icon font at any size, so icons stay sharp on scaled displays.
class GlyphEngine : public QIconEngine {
public:
    GlyphEngine(char16_t glyph, const ThemeColor &color) : m_glyph(glyph), m_color(color) {}

    void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State) override
    {
        painter->save();
        QColor color = m_color();
        if (mode == QIcon::Disabled)
            color.setAlphaF(0.3f);
        painter->setPen(color);
        painter->setFont(iconFont(int(rect.height() * 0.86)));
        painter->drawText(rect, Qt::AlignCenter, QString(QChar(m_glyph)));
        painter->restore();
    }
    QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override
    {
        QPixmap pixmap(size);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::TextAntialiasing);
        paint(&painter, QRect(QPoint(), size), mode, state);
        return pixmap;
    }
    QIconEngine *clone() const override { return new GlyphEngine(m_glyph, m_color); }

private:
    char16_t m_glyph;
    ThemeColor m_color;
};

const char *StyleSheet = R"(
QWidget { font-family: "Roboto", "Segoe UI", sans-serif; font-size: 14px; color: @Text; }
QLabel[caption="true"] { font-size: 12px; color: @Caption; }
QLabel[error="true"] { font-size: 12px; color: @Error; }
QLabel[card="true"] { background: @Surface; padding: 16px 20px; border: 1px solid @Border; }
QToolTip { background: #616161; color: white; border: none; padding: 4px 8px; }
QToolButton { background: transparent; border: none; border-radius: 4px; padding: 5px; }
QToolButton:hover { background: @Hover; }
QToolButton:checked { background: rgba(2,136,209,0.20); }
QToolButton::menu-indicator { image: none; }
QPushButton { background: transparent; border: none; border-radius: 3px; padding: 7px 12px; color: @Primary; font-weight: 500; }
QPushButton:hover { background: rgba(2,136,209,0.10); }
QPushButton:disabled { color: @Disabled; }
QPushButton[raised="true"] { background: @Fill; color: white; }
QPushButton[raised="true"]:hover { background: @FillHover; }
QPushButton[raised="true"]:disabled { background: @Hover; color: @Disabled; }
QToolButton[floating="true"] { background: rgb(255,171,0); border-radius: 28px; }
QToolButton[floating="true"]:hover { background: rgb(255,196,0); }
QLineEdit { background: transparent; border: none; border-bottom: 1px solid @Handle; padding: 4px 2px; selection-background-color: @Fill; selection-color: white; }
QLineEdit:focus { border-bottom: 2px solid @Primary; padding-bottom: 3px; }
QPlainTextEdit, QTextEdit { background: @Surface; border: 1px solid @Border; selection-background-color: @Fill; selection-color: white; }
QMenu { background: @SurfaceRaised; border: 1px solid @BorderStrong; padding: 6px 0; }
QMenu::item { padding: 8px 24px 8px 12px; }
QMenu::item:selected { background: rgba(2,136,209,0.12); }
QMenu::item:disabled { color: @Disabled; }
QTabWidget::pane { border: none; border-top: 1px solid @Border; }
QTabBar { background: @Surface; }
QTabBar::tab { background: @Surface; padding: 12px 16px; border-bottom: 2px solid transparent; color: @CaptionStrong; }
QTabBar::tab:selected { color: @Primary; border-bottom: 2px solid rgb(255,171,0); }
QScrollBar:vertical { background: transparent; width: 10px; }
QScrollBar:horizontal { background: transparent; height: 10px; }
QScrollBar::handle { background: @Handle; border-radius: 5px; min-height: 24px; min-width: 24px; }
QScrollBar::add-line, QScrollBar::sub-line, QScrollBar::add-page, QScrollBar::sub-page { background: none; border: none; width: 0; height: 0; }
QDialog { background: @Surface; }
QSlider::groove:horizontal { height: 2px; background: @Handle; }
QSlider::handle:horizontal { background: @Primary; width: 14px; height: 14px; margin: -6px 0; border-radius: 7px; }
)";

constexpr const char *StyleProperty = "themedStyle";
const QString ModeKey = QStringLiteral("theme");
const QColor OutlineBase(0xC1, 0xCA, 0xD2);
bool darkColors = false;
ThemeMode themeMode = ThemeMode::System;

/// Replaces the names of colours in a style sheet.
QString themed(QString styleSheet)
{
#define FLACI_COLOR(name) {QStringLiteral(#name), color::name}
    static const QHash<QString, ThemeColor> colors{
        FLACI_COLOR(Background), FLACI_COLOR(Surface), FLACI_COLOR(SurfaceRaised), FLACI_COLOR(SurfaceDim),
        FLACI_COLOR(SurfaceHover), FLACI_COLOR(Border), FLACI_COLOR(BorderStrong), FLACI_COLOR(Divider),
        FLACI_COLOR(Hover), FLACI_COLOR(Handle), FLACI_COLOR(Text), FLACI_COLOR(Caption), FLACI_COLOR(CaptionStrong),
        FLACI_COLOR(Strong), FLACI_COLOR(Disabled),
        FLACI_COLOR(Primary), FLACI_COLOR(PrimaryDark), FLACI_COLOR(Error), FLACI_COLOR(Success), FLACI_COLOR(Header),
        FLACI_COLOR(ToolBar), FLACI_COLOR(Fill), FLACI_COLOR(FillHover), FLACI_COLOR(Accent)};
#undef FLACI_COLOR
    static const QRegularExpression name(QStringLiteral("@(\\w+)"));
    for (QRegularExpressionMatch match = name.match(styleSheet); match.hasMatch(); match = name.match(styleSheet)) {
        const auto found = colors.constFind(match.captured(1));
        Q_ASSERT_X(found != colors.cend(), "themed", qPrintable(match.captured()));
        const QColor value = found != colors.cend() ? (*found)() : QColor(Qt::magenta);
        styleSheet.replace(match.capturedStart(), match.capturedLength(),
                           QStringLiteral("rgba(%1,%2,%3,%4)")
                               .arg(value.red()).arg(value.green()).arg(value.blue()).arg(value.alpha()));
    }
    return styleSheet;
}

/// Sets palette and style sheets for the current mode.
void updateColors()
{
    QStyleHints *hints = QGuiApplication::styleHints();
    darkColors = themeMode == ThemeMode::Dark
        || (themeMode == ThemeMode::System && hints->colorScheme() == Qt::ColorScheme::Dark);
    QPalette palette;
    palette.setColor(QPalette::Window, color::Background());
    palette.setColor(QPalette::Base, color::Surface());
    palette.setColor(QPalette::Button, color::SurfaceRaised());
    palette.setColor(QPalette::Text, color::Text());
    palette.setColor(QPalette::WindowText, color::Text());
    palette.setColor(QPalette::ButtonText, color::Text());
    palette.setColor(QPalette::PlaceholderText, darkColors ? QColor(255, 255, 255, 97) : QColor(0, 0, 0, 97));
    palette.setColor(QPalette::Highlight, color::Fill());
    palette.setColor(QPalette::HighlightedText, Qt::white);
    palette.setColor(QPalette::Link, color::Primary());
    palette.setColor(QPalette::LinkVisited, color::Primary());
    palette.setColor(QPalette::Accent, color::Primary());
    if (darkColors) { // Fusion derives frames and check boxes from these
        palette.setColor(QPalette::Light, color::SurfaceDim());
        palette.setColor(QPalette::Midlight, color::SurfaceDim());
        palette.setColor(QPalette::Mid, color::Border());
        palette.setColor(QPalette::Dark, color::BorderStrong());
        palette.setColor(QPalette::Shadow, Qt::black);
        palette.setColor(QPalette::AlternateBase, color::SurfaceDim());
        for (const QPalette::ColorRole role : {QPalette::Text, QPalette::WindowText, QPalette::ButtonText})
            palette.setColor(QPalette::Disabled, role, color::Disabled());
    }
    QApplication::setPalette(palette);
    // Fusion draws the outlines of these a bit darker than the window, which cannot be seen on a dark one
    if (darkColors)
        palette.setColor(QPalette::Window, OutlineBase);
    for (const char *control : {"QRadioButton", "QCheckBox"})
        QApplication::setPalette(palette, control);
    qApp->setStyleSheet(themed(QString::fromLatin1(StyleSheet)));
    for (QWidget *widget : QApplication::allWidgets())
        if (const QVariant style = widget->property(StyleProperty); style.isValid())
            widget->setStyleSheet(themed(style.toString()));
    emit ThemeNotifier::instance().changed();
}

/// Tells Qt the mode too: title bars and dialogs of the system follow it.
void requestScheme()
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    QGuiApplication::styleHints()->setColorScheme(themeMode == ThemeMode::Dark ? Qt::ColorScheme::Dark
                                                  : themeMode == ThemeMode::Light ? Qt::ColorScheme::Light
                                                                                  : Qt::ColorScheme::Unknown);
#endif
}

} // namespace

QColor ThemeColor::operator()() const { return darkColors ? dark : light; }

LightColors::LightColors() : m_previous(std::exchange(darkColors, false)) {}
LightColors::~LightColors() { darkColors = m_previous; }

ThemeNotifier &ThemeNotifier::instance()
{
    static ThemeNotifier notifier;
    return notifier;
}

void applyTheme()
{
    const int id = QFontDatabase::addApplicationFont(QStringLiteral(":/flaci/fonts/fontawesome-webfont.ttf"));
    if (id >= 0)
        iconFamily() = QFontDatabase::applicationFontFamilies(id).value(0);
    QApplication::setStyle(QStringLiteral("Fusion"));
    const QString mode = Storage::instance().value(ModeKey);
    themeMode = mode == QLatin1String("dark") ? ThemeMode::Dark
        : mode == QLatin1String("light")      ? ThemeMode::Light
                                              : ThemeMode::System;
    requestScheme();
    updateColors();
    QObject::connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, &ThemeNotifier::instance(), [] {
        if (themeMode == ThemeMode::System)
            updateColors();
    });
}

void setThemeMode(ThemeMode mode)
{
    themeMode = mode;
    Storage::instance().setValue(ModeKey, mode == ThemeMode::Dark        ? QStringLiteral("dark")
                                              : mode == ThemeMode::Light ? QStringLiteral("light")
                                                                         : QString());
    requestScheme();
    updateColors();
}

bool isDarkTheme() { return darkColors; }

void setThemedStyle(QWidget *widget, const QString &styleSheet)
{
    widget->setProperty(StyleProperty, styleSheet);
    widget->setStyleSheet(themed(styleSheet));
}

QFont iconFont(int pixelSize)
{
    QFont font(iconFamily());
    font.setPixelSize(std::max(1, pixelSize));
    return font;
}

QIcon icon(char16_t glyph, const ThemeColor &color) { return QIcon(new GlyphEngine(glyph, color)); }

QToolButton *iconButton(char16_t glyph, const QString &toolTip, QWidget *parent)
{
    auto *button = new QToolButton(parent);
    button->setIcon(icon(glyph));
    button->setIconSize({20, 20});
    button->setToolTip(toolTip);
    button->setCursor(Qt::PointingHandCursor);
    return button;
}

QPushButton *textButton(const QString &text, bool raised, QWidget *parent)
{
    auto *button = new QPushButton(text, parent);
    button->setProperty("raised", raised);
    button->setCursor(Qt::PointingHandCursor);
    return button;
}

QToolButton *floatingButton(char16_t glyph, const QString &toolTip, QWidget *parent)
{
    auto *button = new QToolButton(parent);
    button->setProperty("floating", true);
    button->setFixedSize(56, 56);
    button->setIcon(icon(glyph, Qt::white));
    button->setIconSize({24, 24});
    button->setToolTip(toolTip);
    button->setCursor(Qt::PointingHandCursor);
    auto *shadow = new QGraphicsDropShadowEffect(button);
    shadow->setBlurRadius(12);
    shadow->setOffset(0, 3);
    shadow->setColor(QColor(0, 0, 0, 90));
    button->setGraphicsEffect(shadow);
    return button;
}

} // namespace flaci::gui
