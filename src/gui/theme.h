// Colours, icon font and style sheet of the application.
#pragma once
#include <QColor>
#include <QFont>
#include <QIcon>
#include <QString>

class QPushButton;
class QToolButton;
class QWidget;

namespace flaci::gui {

namespace color {
inline const QColor Primary{2, 136, 209};
inline const QColor PrimaryLight{41, 182, 246};
inline const QColor PrimaryDark{2, 119, 189};
inline const QColor Accent{255, 171, 0};
inline const QColor Background{238, 238, 238};
inline const QColor Stroke{0x33, 0x33, 0x33};
inline const QColor Selection{2, 136, 255, 51};
inline const QColor SelectedState{0xBE, 0xD9, 0xF1};
inline const QColor Play{255, 215, 64};
inline const QColor ErrorHighlight{255, 0, 0, 51};
} // namespace color

void applyTheme(); ///< loads the fonts and sets palette and style sheet of the application

/// Font Awesome 4.6 glyphs by code point, e.g. icon(0xf067) for "fa-plus".
QFont iconFont(int pixelSize);
QIcon icon(char16_t glyph, const QColor &color = QColor(0x44, 0x44, 0x44));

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
