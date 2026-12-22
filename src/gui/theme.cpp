#include "theme.h"
#include "core/storage.h"

#include <QApplication>
#include <QFontDatabase>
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

struct Families {
    QString icon, body, casual, mono, technical;
};
Families &families()
{
    static Families names;
    return names;
}

QString loadFont(const char *file)
{
    const int id = QFontDatabase::addApplicationFont(QStringLiteral(":/flaci/fonts/%1.ttf").arg(QLatin1String(file)));
    return id >= 0 ? QFontDatabase::applicationFontFamilies(id).value(0) : QString();
}

/// The fonts of the system supply the characters missing in Recursive, e.g. most Greek ones.
QFont textFont(const QString &family, int pixelSize)
{
    QFont font;
    font.setFamilies({family, QStringLiteral("Segoe UI"), QStringLiteral("sans-serif")});
    font.setPixelSize(std::max(1, pixelSize));
    return font;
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
QWidget { font-family: @BodyFont; font-size: 14px; color: @Text; }
QLabel[caption="true"] { font-size: 12px; color: @Caption; }
QLabel[error="true"] { font-size: 12px; color: @Error; }
QLabel[card="true"] { background: transparent; padding: 16px 20px; border: 1px solid transparent; }
QToolTip { background: @Header; color: @Chalk; border: 1px solid @BorderStrong; padding: 5px 8px; }
QToolButton { background: transparent; border: none; border-radius: 8px; padding: 5px; }
QToolButton:hover { background: @Hover; }
QToolButton:focus { background: @Hover; }
QToolButton:checked { background: @ToolActiveFill; }
QToolButton::menu-indicator { image: none; }
QPushButton, QToolButton, QListView, QTabBar { outline: none; }
QPushButton { background: transparent; border: 2px solid transparent; border-radius: 10px; padding: 6px 12px; color: @Primary; font-weight: bold; }
QPushButton:hover { background: @Hover; }
QPushButton:focus { border-color: @Handle; }
QPushButton:disabled { color: @Disabled; }
QPushButton[raised="true"] { background: @Fill; color: white; border-color: @Fill; }
QPushButton[raised="true"]:hover { background: @FillHover; border-color: @FillHover; }
QPushButton[raised="true"]:focus { border-color: @Accent; }
QPushButton[raised="true"]:disabled { background: @Hover; color: @Disabled; border-color: transparent; }
QLineEdit { background: @Surface; border: 2px solid @Border; border-radius: 8px; padding: 5px 8px; selection-background-color: @Fill; selection-color: white; }
QLineEdit:hover { border-color: @BorderStrong; }
QLineEdit:focus { border-color: @Primary; }
QPlainTextEdit, QTextEdit { background: @Surface; border: 2px solid @Border; border-radius: 10px; selection-background-color: @Fill; selection-color: white; }
QPlainTextEdit:focus, QTextEdit:focus { border-color: @Primary; }
QComboBox { background: @Surface; border: 2px solid @Border; border-radius: 8px; padding: 4px 8px; }
QComboBox:hover { border-color: @BorderStrong; }
QComboBox:focus { border-color: @Primary; }
QComboBox::drop-down { border: none; width: 22px; }
QComboBox::down-arrow { image: url(:/flaci/images/chevron.png); width: 12px; height: 12px; }
QComboBox QAbstractItemView { background: @SurfaceRaised; border: 1px solid @BorderStrong; selection-background-color: @SurfaceHover; selection-color: @Text; }
QListWidget, QTableView { background: @Surface; border: 2px solid @Border; border-radius: 10px; gridline-color: @Divider; padding: 2px; }
QListWidget::item { border-radius: 6px; padding: 4px 6px; }
QListWidget::item:selected { background: @SurfaceHover; color: @Text; }
QHeaderView::section { background: @SurfaceDim; color: @Text; border: none; padding: 5px 8px; font-weight: bold; }
QMenu { background: @SurfaceRaised; border: 1px solid @BorderStrong; padding: 6px; }
QMenu::item { padding: 8px 24px 8px 12px; border-radius: 6px; }
QMenu::item:selected { background: @SurfaceHover; }
QMenu::item:disabled { color: @Disabled; }
QMenu::separator { height: 1px; background: @Divider; margin: 5px 8px; }
QTabWidget::pane { border: none; }
QTabWidget::tab-bar { left: 12px; }
QTabBar { background: transparent; }
QTabBar::tab { background: transparent; padding: 13px 14px 11px 14px; margin-right: 4px; border-bottom: 4px solid transparent; color: @Caption; }
QTabBar::tab:hover { color: @Text; border-bottom-color: @Border; }
QTabBar::tab:selected { color: @Text; border-bottom-color: @Accent; }
QTabBar::tab:disabled { color: @Disabled; }
QScrollBar:vertical { background: transparent; width: 12px; margin: 2px; }
QScrollBar:horizontal { background: transparent; height: 12px; margin: 2px; }
QScrollBar::handle { background: @Handle; border-radius: 4px; min-height: 28px; min-width: 28px; }
QScrollBar::handle:hover { background: @Weak; }
QScrollBar::add-line, QScrollBar::sub-line, QScrollBar::add-page, QScrollBar::sub-page { background: none; border: none; width: 0; height: 0; }
QDialog { background: @Surface; }
QRadioButton::indicator { width: 14px; height: 14px; border: 2px solid @Weak; border-radius: 9px; background: @Surface; }
QRadioButton::indicator:hover, QRadioButton::indicator:focus { border-color: @Primary; }
QRadioButton::indicator:checked { border-color: @Primary; background: qradialgradient(cx:0.5, cy:0.5, radius:0.5, fx:0.5, fy:0.5, stop:0 @Primary, stop:0.55 @Primary, stop:0.65 @Surface, stop:1 @Surface); }
QSlider::groove:horizontal { height: 4px; border-radius: 2px; background: @Handle; }
QSlider::handle:horizontal { background: @Accent; border: 2px solid @Text; width: 14px; height: 14px; margin: -7px 0; border-radius: 9px; }
)";

constexpr const char *StyleProperty = "themedStyle";
const QString ModeKey = QStringLiteral("theme");
const QString ColorsKey = QStringLiteral("colorTheme");
constexpr const char *ColorsNames[] = {"chalkboard", "blueprint", "arcade", "classic"}; ///< in the storage
const QColor OutlineBase(0xC4, 0xD6, 0xCC);
bool darkColors = false;
// without a choice in the storage:
constexpr ThemeMode DefaultMode = ThemeMode::Light;
constexpr ColorTheme DefaultColors = ColorTheme::Classic;
ThemeMode themeMode = DefaultMode;
ColorTheme currentColors = DefaultColors;

/// Replaces the names of colours and fonts in a style sheet.
QString themed(QString styleSheet)
{
    const QString fontList = QStringLiteral("\"%1\", \"Segoe UI\", sans-serif");
    styleSheet.replace(QLatin1String("@BodyFont"), fontList.arg(families().body));
    styleSheet.replace(QLatin1String("@MonoFont"), fontList.arg(families().mono));
    const QFont heading = displayFont(1); // also sets the weight, so the name has to stand at the end of a declaration
    styleSheet.replace(QLatin1String("@DisplayFont"),
                       fontList.arg(heading.families().constFirst())
                           + (heading.bold() ? QLatin1String("; font-weight: bold") : QLatin1String("")));
#define FLACI_COLOR(name) {QStringLiteral(#name), color::name}
    static const QHash<QString, ThemeColor> colors{
        FLACI_COLOR(Background), FLACI_COLOR(Surface), FLACI_COLOR(SurfaceRaised), FLACI_COLOR(SurfaceDim),
        FLACI_COLOR(SurfaceHover), FLACI_COLOR(Border), FLACI_COLOR(BorderStrong), FLACI_COLOR(Divider),
        FLACI_COLOR(Hover), FLACI_COLOR(Handle), FLACI_COLOR(Text), FLACI_COLOR(Caption), FLACI_COLOR(CaptionStrong),
        FLACI_COLOR(Strong), FLACI_COLOR(Disabled),
        FLACI_COLOR(Primary), FLACI_COLOR(PrimaryDark), FLACI_COLOR(Error), FLACI_COLOR(Success), FLACI_COLOR(Header),
        FLACI_COLOR(ToolBar), FLACI_COLOR(ToolBarText), FLACI_COLOR(ToolActive), FLACI_COLOR(ToolActiveFill),
        FLACI_COLOR(Fill), FLACI_COLOR(FillHover), FLACI_COLOR(Accent), FLACI_COLOR(Chalk), FLACI_COLOR(Weak),
        FLACI_COLOR(Languages), FLACI_COLOR(RegExp), FLACI_COLOR(Grammars), FLACI_COLOR(Automata),
        FLACI_COLOR(Compilers)};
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
    // Fusion draws the outlines of check boxes a bit darker than the window, which cannot be seen on a dark one
    if (darkColors)
        palette.setColor(QPalette::Window, OutlineBase);
    QApplication::setPalette(palette, "QCheckBox");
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

QColor ThemeColor::operator()() const { return of(currentColors, darkColors); }
QColor ThemeColor::light() const { return of(currentColors, false); }
QColor ThemeColor::dark() const { return of(currentColors, true); }

LightColors::LightColors() : m_previous(std::exchange(darkColors, false)) {}
LightColors::~LightColors() { darkColors = m_previous; }

PreviewColors::PreviewColors(ColorTheme theme) : m_previous(std::exchange(currentColors, theme)) {}
PreviewColors::~PreviewColors() { currentColors = m_previous; }

ThemeNotifier &ThemeNotifier::instance()
{
    static ThemeNotifier notifier;
    return notifier;
}

void applyTheme()
{
    if (families().icon.isEmpty()) {
        families() = {loadFont("fontawesome-webfont"), loadFont("RecursiveSansLnrSt-Regular"),
                      loadFont("RecursiveSansCslSt-ExtraBd"), loadFont("RecursiveMonoCslSt-Med"),
                      loadFont("RecursiveMonoLnrSt-Bold")};
        loadFont("RecursiveSansLnrSt-Italic");
        loadFont("RecursiveSansLnrSt-Bold");
        QApplication::setFont(bodyFont(14));
    }
    QApplication::setStyle(QStringLiteral("Fusion"));
    const QString mode = Storage::instance().value(ModeKey);
    themeMode = mode == QLatin1String("dark") ? ThemeMode::Dark
        : mode == QLatin1String("light")      ? ThemeMode::Light
        : mode == QLatin1String("system")     ? ThemeMode::System
                                              : DefaultMode;
    const QByteArray colors = Storage::instance().value(ColorsKey).toLatin1();
    currentColors = DefaultColors;
    for (ColorTheme theme : AllColorThemes)
        if (colors == ColorsNames[int(theme)])
            currentColors = theme;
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
                                                                         : QStringLiteral("system"));
    requestScheme();
    updateColors();
}

void setColorTheme(ColorTheme theme)
{
    currentColors = theme;
    Storage::instance().setValue(ColorsKey, QString::fromLatin1(ColorsNames[int(theme)]));
    updateColors();
}

ColorTheme colorTheme() { return currentColors; }
ThemeMode currentThemeMode() { return themeMode; }
bool isDarkTheme() { return darkColors; }

ThemeLook themeLook()
{
    using enum ThemeLook::Pattern;
    switch (currentColors) {
    case ColorTheme::Chalkboard: return {true, Dots};
    case ColorTheme::Blueprint: return {false, Lines};
    case ColorTheme::Arcade: return {false, Crosses};
    case ColorTheme::Classic: return {false, None};
    }
    return {false, None};
}

void setThemedStyle(QWidget *widget, const QString &styleSheet)
{
    widget->setProperty(StyleProperty, styleSheet);
    widget->setStyleSheet(themed(styleSheet));
}

QFont displayFont(int pixelSize)
{
    switch (currentColors) {
    case ColorTheme::Blueprint: {
        QFont font = textFont(families().technical, pixelSize * 9 / 10); // wide letters
        font.setBold(true);
        return font;
    }
    case ColorTheme::Classic: return bodyFont(pixelSize, true);
    default: return textFont(families().casual, pixelSize);
    }
}
QFont monoFont(int pixelSize) { return textFont(families().mono, pixelSize); }
QString monoFamily() { return families().mono; }
QFont bodyFont(int pixelSize, bool bold)
{
    QFont font = textFont(families().body, pixelSize);
    font.setBold(bold);
    return font;
}

QFont iconFont(int pixelSize)
{
    QFont font(families().icon);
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

} // namespace flaci::gui
