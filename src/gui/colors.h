// The colours of the application. Every theme has a light and a dark variant.
#pragma once
#include <QColor>
#include <array>

namespace flaci::gui {

enum class ColorTheme { Chalkboard, Blueprint, Arcade, Classic };
/// In the order of the theme picker.
inline constexpr ColorTheme AllColorThemes[] = {ColorTheme::Classic, ColorTheme::Chalkboard, ColorTheme::Blueprint,
                                                ColorTheme::Arcade};

/// The light and the dark variant of a colour, as 0xRRGGBB.
struct Shades {
    QColor light;
    QColor dark;
    constexpr Shades(QRgb light, QRgb dark) : light(QColor(light)), dark(QColor(dark)) {}
    Shades(const QColor &light, const QColor &dark) : light(light), dark(dark) {}
};

/// A colour of the user interface; calling it returns the one to use now.
class ThemeColor {
public:
    /// The same in every theme.
    ThemeColor(const QColor &light, const QColor &dark) : m_shades{{{light, dark}, {light, dark}, {light, dark}, {light, dark}}} {}
    explicit(false) ThemeColor(Qt::GlobalColor both) : ThemeColor(QColor(both), QColor(both)) {}
    ThemeColor(const Shades &chalkboard, const Shades &blueprint, const Shades &arcade, const Shades &classic)
        : m_shades{chalkboard, blueprint, arcade, classic} {}

    QColor operator()() const;
    QColor light() const;                                 ///< of the current theme
    QColor dark() const;
    const QColor &of(ColorTheme theme, bool dark) const { return dark ? m_shades[size_t(theme)].dark : m_shades[size_t(theme)].light; }
    /// The same colour with other opacities, 0 to 255.
    ThemeColor faded(int light, int dark) const
    {
        ThemeColor result = *this;
        for (Shades &shades : result.m_shades) {
            shades.light.setAlpha(light);
            shades.dark.setAlpha(dark);
        }
        return result;
    }

private:
    std::array<Shades, std::size(AllColorThemes)> m_shades;
};

/// Style sheets use most of these by name, e.g. "color: @Text", see setThemedStyle().
namespace color {
// clang-format off
//                                      Chalkboard            Blueprint             Arcade                Classic
// texts, first because others are derived from them
inline const ThemeColor Text          {{0x16302A, 0xF3F1E4}, {0x0E2A52, 0xF2F7FF}, {0x2A1747, 0xF6EFFF}, {0x212121, 0xE4E6E8}};
inline const ThemeColor Strong        {{0x0C1F1A, 0xF3F1E4}, {0x081B38, 0xF2F7FF}, {0x1A0B30, 0xF6EFFF}, {0x000000, 0xE4E6E8}};
inline const ThemeColor Icon          {{0x2C4D44, 0xDAE0D3}, {0x27497A, 0xD5E4F8}, {0x4A3370, 0xDCCDF2}, {0x444444, 0xC4C8CC}};
inline const ThemeColor Weak          {{0x7D938B, 0x8FADA2}, {0x7389A8, 0x9DBBE2}, {0x8C7BA6, 0xA58FC9}, {0x8A8A8A, 0x8A9096}};
inline const ThemeColor Caption       = Text.faded(170, 178);
inline const ThemeColor CaptionStrong = Text.faded(190, 200);
inline const ThemeColor Disabled      = Text.faded(90, 85);
// surfaces
inline const ThemeColor Background    {{0xEFF4F2, 0x16322B}, {0xE9F0FA, 0x103A73}, {0xF5F0FC, 0x1C1230}, {0xEEEEEE, 0x181A1D}};
inline const ThemeColor Surface       {{0xFFFFFF, 0x1D3D35}, {0xFFFFFF, 0x174585}, {0xFFFFFF, 0x271A42}, {0xFFFFFF, 0x24272B}};
inline const ThemeColor SurfaceRaised {{0xFFFFFF, 0x264B41}, {0xFFFFFF, 0x1F5194}, {0xFFFFFF, 0x322253}, {0xFFFFFF, 0x2D3136}}; ///< menus and small panels above others
inline const ThemeColor SurfaceDim    {{0xE6EEEA, 0x2A5247}, {0xDCE7F5, 0x265A9F}, {0xEAE0F7, 0x3C2A62}, {0xF3F3F3, 0x33383E}};
inline const ThemeColor SurfaceHover  {{0xFFF1BF, 0x5C5A2E}, {0xFFE6C7, 0x6A5A55}, {0xFFDDEE, 0x6A2F63}, {0xCEE5F1, 0x2B4455}};
inline const ThemeColor Border        {{0xD0DDD7, 0x365D52}, {0xC3D4EA, 0x3A6DB0}, {0xD9CAEE, 0x4A3678}, {0xDDDDDD, 0x3E4349}};
inline const ThemeColor BorderStrong  {{0xB3C6BE, 0x497367}, {0x9DB7D8, 0x5B8BC9}, {0xBBA3DC, 0x6B529E}, {0xC4C4C4, 0x4F565E}};
inline const ThemeColor Divider       {{0xE2EBE7, 0x2F554A}, {0xDCE6F3, 0x2F62A6}, {0xE8DEF5, 0x3E2D66}, {0xEEEEEE, 0x383D43}};
inline const ThemeColor Hover         = Text.faded(22, 28);
inline const ThemeColor Handle        = Text.faded(80, 80); ///< scroll bars, lines of input fields
inline const ThemeColor Grid          = Text.faded(34, 30); ///< pattern behind diagrams
// highlighted texts and icons
inline const ThemeColor Primary       {{0x136B55, 0xF7D774}, {0x1750AC, 0xFFC27A}, {0x7A2BBF, 0x63E2DF}, {0x0277BD, 0x5AB8F0}};
inline const ThemeColor PrimaryLight  {{0x2A8C72, 0xF7D774}, {0x2E6DCE, 0xFFC27A}, {0x9546DB, 0x63E2DF}, {0x0288D1, 0x5AB8F0}};
inline const ThemeColor PrimaryDark   {{0x0F5745, 0xF7D774}, {0x113F8A, 0xFFC27A}, {0x651FA3, 0x63E2DF}, {0x01579B, 0x5AB8F0}};
inline const ThemeColor Accent        {{0xF2C230, 0xF7D774}, {0xF28C28, 0xFFB45C}, {0xE83E94, 0xFF78BA}, {0xFFAB00, 0xFFAB00}};
inline const ThemeColor Error         {{0xC62F2B, 0xFF9C8F}, {0xC62F2B, 0xFFA79B}, {0xC4213F, 0xFF8FA0}, {0xD32F2F, 0xFF7B72}};
inline const ThemeColor Success       {{0x137A48, 0x98E0A9}, {0x137A48, 0x9BEBB4}, {0x0F7A55, 0x7CEFB2}, {0x008000, 0x6CCB78}};
// areas with light texts and icons in both variants
inline const ThemeColor Header        {{0x173D34, 0x0F2620}, {0x123A78, 0x0A2A57}, {0x2F1A57, 0x120A20}, {0x01579B, 0x0A3553}};
inline const ThemeColor Chalk         {{0xF3F1E4, 0xF3F1E4}, {0xF2F7FF, 0xF2F7FF}, {0xF6EFFF, 0xF6EFFF}, {0xFFFFFF, 0xFFFFFF}}; ///< texts on the header
inline const ThemeColor Fill          {{0x136B55, 0x237D66}, {0x1750AC, 0x2F74C9}, {0x7A2BBF, 0x8A3FD1}, {0x0277BD, 0x0274B3}};
inline const ThemeColor FillHover     {{0x0F5745, 0x2B9177}, {0x113F8A, 0x3A82DA}, {0x651FA3, 0x9B52E0}, {0x01579B, 0x0386CE}};
// tool bars
inline const ThemeColor ToolBar       {{0xDDE9E4, 0x22463C}, {0xD5E3F5, 0x1B4C8E}, {0xE6DAF6, 0x2D1E4C}, {0xE1EEF6, 0x1F2D38}};
inline const ThemeColor ToolBarText   {{0x173D34, 0xF3F1E4}, {0x123A78, 0xF2F7FF}, {0x2F1A57, 0xF6EFFF}, {0x0B3F61, 0xE4E6E8}};
inline const ThemeColor ToolActive    {{0x5C4400, 0xF7D774}, {0x6B3200, 0xFFC27A}, {0x7D0F4A, 0xFF9CCD}, {0x5A3C00, 0xFFC04D}};
inline const ThemeColor ToolActiveFill{{QColor(0xFBDD7A), QColor(247, 215, 116, 45)}, {QColor(0xFFCF99), QColor(255, 180, 92, 55)},
                                       {QColor(0xFFC7E2), QColor(255, 120, 186, 50)}, {QColor(0xFFDF99), QColor(255, 171, 0, 45)}};
// one colour for each module: markers and pieces of chalk
inline const ThemeColor Languages     {{0xB97A00, 0xF7D774}, {0xB36B00, 0xFFD98A}, {0xB06A00, 0xFFD866}, {0xB26A00, 0xFFCA5C}};
inline const ThemeColor RegExp        {{0xD13F5E, 0xFBA3B0}, {0xC93A55, 0xFFB0B8}, {0xD6256F, 0xFF8AC0}, {0xC62850, 0xF79AAE}};
inline const ThemeColor Grammars      {{0x2268B8, 0x97C8F7}, {0x1750AC, 0xA9D4FF}, {0x2D5BD1, 0x8FB8FF}, {0x0277BD, 0x7CC6F5}};
inline const ThemeColor Automata      {{0x138659, 0x9AE6B0}, {0x0F7F62, 0xA2EFC4}, {0x0B8478, 0x63E2DF}, {0x2E7D32, 0x8FDB98}};
inline const ThemeColor Compilers     {{0x7A4CB8, 0xCDB5F3}, {0x6A4BB5, 0xD6C6FF}, {0x7A2BBF, 0xD3A8FF}, {0x6A4BB5, 0xC5B3F2}};
// diagrams
inline const ThemeColor Stroke        {{0x213B34, 0xECEBDD}, {0x173E7A, 0xEAF2FF}, {0x33204F, 0xECE0FB}, {0x333333, 0xD0D4D8}};
inline const ThemeColor NewTransition {{0x2268B8, 0x97C8F7}, {0xD36A00, 0xFFC27A}, {0xE83E94, 0xFF78BA}, {0x1976D2, 0x5AAAFA}};
inline const ThemeColor Selection     = NewTransition.faded(60, 90);
inline const ThemeColor SelectedState {{0xCFE5FA, 0x2E5E74}, {0xFFE0BD, 0x5F6488}, {0xFFD0E6, 0x6A2F63}, {0xBED9F1, 0x234F74}};
inline const ThemeColor Play          {{0xFFD740, 0x7D681A}, {0xFFD740, 0x8A6A1C}, {0xFFD740, 0x86601F}, {0xFFD740, 0x6E5600}};
inline const ThemeColor ErrorHighlight{QColor(255, 0, 0, 51), QColor(255, 110, 100, 110)};
inline const ThemeColor TapeOutput    {{0xFFFAE3, 0x4B502E}, {0xFFF5E6, 0x4A5A80}, {0xFFF3FA, 0x4B2E52}, {0xFFFFEE, 0x3A3A2C}};
// syntax diagrams and parse trees
inline const ThemeColor RuleBox       {{0xE3EEFA, 0x244950}, {0xDFEAF9, 0x1F5194}, {0xF0E8FB, 0x322253}, {0xF3D9FB, 0x382E3E}};
inline const ThemeColor NonterminalBox{{0xB5D5F7, 0x366888}, {0xAECBF2, 0x3D7AC6}, {0xD6BBF5, 0x694699}, {0xF1C6FF, 0x604070}};
inline const ThemeColor TerminalBox   {{0xFFF1BF, 0x6B6028}, {0xFFE3C2, 0x7A6248}, {0xFFD6E9, 0x7B3162}, {0xFFF6C6, 0x574D22}};
inline const ThemeColor AddBox        {{0xF5FAFF, 0x335F68}, {0xF6FAFF, 0x2C64AC}, {0xFBF7FF, 0x46326F}, {0xF9ECFD, 0x4A3D52}};
inline const ThemeColor NonterminalNode{{0xFFEEE2, 0x4A4A34}, {0xFFEBD6, 0x4F5A7C}, {0xFFE3F0, 0x55284F}, {0xFFF0F0, 0x453028}};
inline const ThemeColor TableHead     {{0xCFE2F6, 0x2B5460}, {0xC9DCF5, 0x2D66B0}, {0xE2D2F7, 0x46326F}, {0xC3E0F1, 0x2B4455}};
inline const ThemeColor EscapeBox     {{0xBFE8CF, 0x2F7459}, {0xC2E6DC, 0x2A7C86}, {0xBFEDEA, 0x23696C}, {0xBADA55, 0x4C6112}};
inline const ThemeColor SetBox        {{0xF8D3DA, 0x5E4848}, {0xD3E0F3, 0x35619C}, {0xE3D5F5, 0x46326F}, {0xCBCBBA, 0x2C2F2A}};
// grammar notation
inline const ThemeColor Nonterminal   {{0xC44500, 0xFFB380}, {0xC44500, 0xFFC08F}, {0xC21D72, 0xFF9CCD}, {0xD84A00, 0xFF9A62}};
inline const ThemeColor Terminal      {{0x1D4EC2, 0x9FCBFF}, {0x1750AC, 0xB4D8FF}, {0x3B46C4, 0x8FE9E6}, {0x0000FF, 0x82B4FF}};
inline const ThemeColor Epsilon       {{0x8A5A00, 0xE8C07D}, {0x8A5A00, 0xF2D09A}, {0x8A5A00, 0xF2CE7E}, {0xAA5500, 0xD9A066}};
// clang-format on
} // namespace color

} // namespace flaci::gui
