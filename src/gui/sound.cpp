#include "sound.h"

#ifdef Q_OS_WIN
#include <qt_windows.h>
// after windows.h
#include <mmsystem.h>
#else
#include <QCoreApplication>
#include <QDir>
#include <QPointer>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryFile>
#endif

namespace flaci::gui {

#ifdef Q_OS_WIN

void playSound(const QByteArray &wav)
{
    static QByteArray current; // has to stay valid while it is played
    PlaySoundW(nullptr, nullptr, 0);
    current = wav;
    if (!current.isEmpty())
        PlaySoundW(reinterpret_cast<LPCWSTR>(current.constData()), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
}

#else

void playSound(const QByteArray &wav)
{
    static QPointer<QProcess> player;
    delete player;
    if (wav.isEmpty())
        return;
    for (const char *name : {"afplay", "paplay", "aplay"}) {
        const QString program = QStandardPaths::findExecutable(QString::fromLatin1(name));
        if (program.isEmpty())
            continue;
        player = new QProcess(QCoreApplication::instance());
        auto *file = new QTemporaryFile(QDir::temp().filePath(QStringLiteral("flaci-XXXXXX.wav")), player);
        if (file->open()) {
            file->write(wav);
            file->close();
            player->start(program, {file->fileName()});
        }
        return;
    }
}

#endif

} // namespace flaci::gui
