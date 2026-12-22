// Themes, fonts and style sheet of the application. The colours are in colors.h.
#pragma once
#include "colors.h"

#include <QFont>
#include <QIcon>
#include <QObject>
#include <QString>

class QPushButton;
class QToolButton;
class QWidget;

namespace flaci::gui {

enum class ThemeMode { System, Light, Dark };

/// Loads the fonts and sets palette and style sheet of the application as chosen by the user.
void applyTheme();
void setThemeMode(ThemeMode mode); ///< switches at once and remembers the choice
ThemeMode currentThemeMode();
bool isDarkTheme();
void setColorTheme(ColorTheme theme); ///< switches at once and remembers the choice
ColorTheme colorTheme();

/// What distinguishes the themes besides their colours.
struct ThemeLook {
    enum class Pattern { Dots, Lines, Crosses, None };
    bool handDrawn;  ///< lines waver, in the dark variant they look like chalk
    Pattern pattern; ///< behind diagrams
};
ThemeLook themeLook();

/// Tells widgets that keep coloured content, e.g. HTML, to create it again.
class ThemeNotifier : public QObject {
    Q_OBJECT
public:
    static ThemeNotifier &instance();
signals:
    void changed();
};

/// Uses the light colours as long as it exists: pictures for documents are the same in both themes.
class LightColors {
public:
    LightColors();
    ~LightColors();
    LightColors(const LightColors &) = delete;
    LightColors &operator=(const LightColors &) = delete;

private:
    bool m_previous;
};

/// Uses another theme as long as it exists, to draw a preview of it.
class PreviewColors {
public:
    explicit PreviewColors(ColorTheme theme);
    ~PreviewColors();
    PreviewColors(const PreviewColors &) = delete;
    PreviewColors &operator=(const PreviewColors &) = delete;

private:
    ColorTheme m_previous;
};

/// Style sheet with colours by name; follows the theme.
void setThemedStyle(QWidget *widget, const QString &styleSheet);

/// Cuts of the font Recursive, by the names used in style sheets: @DisplayFont, @BodyFont, @MonoFont.
QFont displayFont(int pixelSize); ///< headings, depends on the theme
QFont bodyFont(int pixelSize, bool bold = false);
QFont monoFont(int pixelSize);    ///< symbols, words and grammars
QString monoFamily();

/// Font Awesome 4.6 glyphs by code point, e.g. icon(0xf067) for "fa-plus".
QFont iconFont(int pixelSize);
QIcon icon(char16_t glyph, const ThemeColor &color = color::Icon);

namespace fa {
inline constexpr char16_t Search = 0xf002, Check = 0xf00c, Times = 0xf00d, Trash = 0xf1f8, Home = 0xf015,
    Download = 0xf019, Play = 0xf04b, Pause = 0xf04c, Stop = 0xf04d, StepForward = 0xf051, StepBackward = 0xf048,
    FastForward = 0xf050, FastBackward = 0xf049, Plus = 0xf067, Minus = 0xf068, Undo = 0xf0e2, Repeat = 0xf01e,
    Pencil = 0xf040, Copy = 0xf0c5, FolderOpen = 0xf07c, Bars = 0xf0c9, Th = 0xf00a, Random = 0xf074,
    SearchPlus = 0xf00e, SearchMinus = 0xf010, Magic = 0xf0d0, Cog = 0xf013, Save = 0xf0c7, Picture = 0xf03e,
    Keyboard = 0xf11c, Table = 0xf0ce, Refresh = 0xf021, ArrowRight = 0xf061, ArrowLeft = 0xf060, Info = 0xf129,
    Question = 0xf128, Warning = 0xf071, Code = 0xf121, Comment = 0xf075,
    Globe = 0xf0ac, Link = 0xf0c1, User = 0xf007, PaintBrush = 0xf1fc;
} // namespace fa

/// Flat button showing only an icon with a tooltip.
QToolButton *iconButton(char16_t glyph, const QString &toolTip, QWidget *parent = nullptr);
/// Flat text button in the primary colour; `raised` draws a filled one.
QPushButton *textButton(const QString &text, bool raised = false, QWidget *parent = nullptr);

} // namespace flaci::gui
