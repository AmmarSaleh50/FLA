#pragma once
#include "gui/module.h"

#include <QIcon>

namespace flaci::gui {
/// The pictograms of the start page and the module menu.
QIcon moduleIcon(ModuleId module);
QIcon sunIcon();  ///< white; the sun of the icon font looks like a gear
QIcon moonIcon(); ///< white and filled
QString moduleTitle(ModuleId module);
} // namespace flaci::gui
