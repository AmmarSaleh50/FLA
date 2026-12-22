// Helpers for the widgets of this module.
#pragma once
#include <QString>
#include <functional>

class QWidget;

namespace flaci::automata {

/// Symbols like "&" must not become keyboard shortcuts of buttons and menus.
inline QString buttonText(QString text) { return text.replace(QLatin1Char('&'), QStringLiteral("&&")); }

/// Runs the work in another thread while the window keeps repainting; input is blocked and a wait dialog
/// appears if it takes longer. Errors thrown by the work are thrown here.
void runInBackground(QWidget *parent, const std::function<void()> &work);

/// Shows text to copy, e.g. LaTeX code. `actionText` adds a button that closes the dialog; true if it was used.
bool showCopyDialog(QWidget *parent, const QString &title, const QString &html, const QString &text,
                    const QString &actionText = {});

} // namespace flaci::automata
