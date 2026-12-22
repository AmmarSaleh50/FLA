// Names, symbols and colours of the modules, and the icons of the theme button.
#pragma once
#include "gui/module.h"
#include "gui/theme.h"

#include <QIcon>

namespace flaci::gui {

inline constexpr ModuleId AllModules[] = {ModuleId::Home,     ModuleId::Languages, ModuleId::RegExp,
                                          ModuleId::Grammars, ModuleId::Automata,  ModuleId::Compilers};

QString moduleTitle(ModuleId module);
QString moduleSymbol(ModuleId module); ///< in the notation of the subject, e.g. "δ" for automata
const ThemeColor &moduleColor(ModuleId module);

QIcon sunIcon(); ///< white, for the header
QIcon moonIcon();

} // namespace flaci::gui
