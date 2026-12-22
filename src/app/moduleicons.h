#pragma once
#include "gui/module.h"

#include <QIcon>

namespace flaci::gui {
/// The pictograms of the start page and the module menu.
QIcon moduleIcon(ModuleId module);
QString moduleTitle(ModuleId module);
} // namespace flaci::gui
