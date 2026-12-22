// Table of the FIRST and FOLLOW sets with the LL(1) requirements.
#pragma once
#include "core/grammar.h"

class QWidget;

namespace flaci::gui {

QString ll1Html(const LL1Result &result);
void showLL1Dialog(QWidget *parent, const LL1Result &result);
/// Large dialog with selectable, scrollable HTML.
void showHtmlDialog(QWidget *parent, const QString &title, const QString &html, const QSize &size);

} // namespace flaci::gui
