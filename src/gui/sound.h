#pragma once
#include <QByteArray>

namespace flaci::gui {
/// Plays a WAV file in the background instead of the one played before. Empty data only stops it.
void playSound(const QByteArray &wav);
} // namespace flaci::gui
