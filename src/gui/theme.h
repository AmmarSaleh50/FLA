// Colours, icon font and style sheet of the application.
#pragma once
#include <QColor>
#include <QFont>
#include <QIcon>
#include <QObject>
#include <QString>

class QPushButton;
class QToolButton;
class QWidget;

namespace flaci::gui {

/// A colour of the light and of the dark theme; calling it returns the one to use now.
struct ThemeColor {
    QColor light;
    QColor dark;
    ThemeColor(const QColor &light, const QColor &dark) : light(light), dark(dark) {}
    explicit(false) ThemeColor(Qt::GlobalColor both) : light(both), dark(both) {}
    QColor operator()() const;
};

/// Style sheets use these colours by name, e.g. "color: @Text", see setThemedStyle().
namespace color {
// surfaces
inline const ThemeColor Background{{238, 238, 238}, {0x18, 0x1A, 0x1D}};
inline const ThemeColor Surface{Qt::white, {0x24, 0x27, 0x2B}};
inline const ThemeColor SurfaceRaised{Qt::white, {0x2D, 0x31, 0x36}}; ///< menus and small panels above others
inline const ThemeColor SurfaceDim{{0xF3, 0xF3, 0xF3}, {0x33, 0x38, 0x3E}};
inline const ThemeColor SurfaceHover{{0xCE, 0xE5, 0xF1}, {0x2B, 0x44, 0x55}};
inline const ThemeColor Border{{0xDD, 0xDD, 0xDD}, {0x3E, 0x43, 0x49}};
inline const ThemeColor BorderStrong{{0xCC, 0xCC, 0xCC}, {0x4A, 0x50, 0x57}};
inline const ThemeColor Divider{{0xEE, 0xEE, 0xEE}, {0x38, 0x3D, 0x43}};
inline const ThemeColor Hover{{0, 0, 0, 20}, {255, 255, 255, 26}};
inline const ThemeColor Handle{{0, 0, 0, 64}, {255, 255, 255, 64}}; ///< scroll bars, lines of input fields
// texts
inline const ThemeColor Text{{0x21, 0x21, 0x21}, {0xE4, 0xE6, 0xE8}};
inline const ThemeColor Caption{{0, 0, 0, 138}, {255, 255, 255, 153}};
inline const ThemeColor CaptionStrong{{0, 0, 0, 153}, {255, 255, 255, 175}};
inline const ThemeColor Strong{Qt::black, {0xE4, 0xE6, 0xE8}};
inline const ThemeColor Disabled{{0, 0, 0, 77}, {255, 255, 255, 77}};
inline const ThemeColor Icon{{0x44, 0x44, 0x44}, {0xC4, 0xC8, 0xCC}};
inline const ThemeColor Weak{{0x99, 0x99, 0x99}, {0x8A, 0x90, 0x96}};
inline const ThemeColor Primary{{2, 136, 209}, {0x5A, 0xB8, 0xF0}}; ///< texts and icons
inline const ThemeColor PrimaryLight{{41, 182, 246}, {0x5A, 0xB8, 0xF0}};
inline const ThemeColor PrimaryDark{{2, 119, 189}, {0x5A, 0xB8, 0xF0}};
inline const ThemeColor Error{Qt::red, {0xFF, 0x7B, 0x72}};
inline const ThemeColor Success{{0, 128, 0}, {0x6C, 0xCB, 0x78}};
// areas with white texts and icons
inline const ThemeColor Header{{2, 136, 209}, {0x0B, 0x4A, 0x70}};
inline const ThemeColor ToolBar{{2, 119, 189}, {0x0A, 0x3E, 0x5E}};
inline const ThemeColor Fill{{2, 136, 209}, {0x02, 0x74, 0xB3}};
inline const ThemeColor FillHover{{2, 119, 189}, {0x03, 0x86, 0xCE}};
inline const ThemeColor Accent{{255, 171, 0}, {255, 171, 0}};
// diagrams
inline const ThemeColor Stroke{{0x33, 0x33, 0x33}, {0xD0, 0xD4, 0xD8}};
inline const ThemeColor Selection{{2, 136, 255, 51}, {70, 165, 255, 90}};
inline const ThemeColor SelectedState{{0xBE, 0xD9, 0xF1}, {0x23, 0x4F, 0x74}};
inline const ThemeColor Play{{255, 215, 64}, {0x6E, 0x56, 0x00}};
inline const ThemeColor ErrorHighlight{{255, 0, 0, 51}, {255, 80, 80, 100}};
// grammar notation
inline const ThemeColor Nonterminal{{0xFF, 0x55, 0x00}, {0xFF, 0x9A, 0x62}};
inline const ThemeColor Terminal{Qt::blue, {0x82, 0xB4, 0xFF}};
inline const ThemeColor Epsilon{{0xAA, 0x55, 0x00}, {0xD9, 0xA0, 0x66}};
} // namespace color

enum class ThemeMode { System, Light, Dark };

/// Loads the fonts and sets palette and style sheet of the application as chosen by the user.
void applyTheme();
void setThemeMode(ThemeMode mode); ///< switches at once and remembers the choice
bool isDarkTheme();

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

/// Style sheet with colours by name; follows the theme.
void setThemedStyle(QWidget *widget, const QString &styleSheet);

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
    Globe = 0xf0ac, Link = 0xf0c1, User = 0xf007;
} // namespace fa

/// Flat button showing only an icon with a tooltip.
QToolButton *iconButton(char16_t glyph, const QString &toolTip, QWidget *parent = nullptr);
/// Flat text button in the primary colour; `raised` draws a filled one.
QPushButton *textButton(const QString &text, bool raised = false, QWidget *parent = nullptr);
/// Round floating action button.
QToolButton *floatingButton(char16_t glyph, const QString &toolTip, QWidget *parent = nullptr);

} // namespace flaci::gui
