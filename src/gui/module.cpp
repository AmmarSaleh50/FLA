#include "module.h"

namespace flaci::gui {

Navigator &Navigator::instance()
{
    static Navigator navigator;
    return navigator;
}

} // namespace flaci::gui
