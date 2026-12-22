// Dialogs for the content of an element: choice of a compiler and source code.
#pragma once
#include "diagram.h"

#include <optional>

class QWidget;

namespace flaci::gui {

std::optional<tdiag::SourceChoice> askSource(QWidget *parent, const tdiag::Diagram &diagram,
                                             const tdiag::Element &element);
std::optional<QString> askCode(QWidget *parent, const tdiag::Element &element);

} // namespace flaci::gui
