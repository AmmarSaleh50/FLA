// The icons of the program to choose from. They are the files resources/icons/<name>.svg.
#pragma once
#include <QIcon>

namespace flaci::gui {

struct AppIcon {
    const char *name;  ///< of the file and in the storage
    const char *title; ///< key of the text
};
inline constexpr AppIcon AppIcons[] = {
    {"delta", "ICONDELTA"}, {"letters", "ICONLETTERS"}, {"tape", "ICONTAPE"},
    {"words", "ICONWORDS"}, {"graph", "ICONGRAPH"}, {"transition", "ICONTRANSITION"},
    {"hierarchy", "ICONHIERARCHY"}, {"tree", "ICONTREE"}, {"start", "ICONSTART"},
    {"key", "ICONKEY"}, {"arrival", "ICONARRIVAL"}, {"robot", "ICONROBOT"}};
inline constexpr int DefaultAppIcon = 2; ///< also the one of the exe file: resources/images/flaLogo.ico

QIcon appIcon(int index); ///< sharp at any size
int currentAppIcon();     ///< from the storage
void setAppIcon(int index);
void applyAppIcon();      ///< to all windows

} // namespace flaci::gui
