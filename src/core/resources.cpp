#include "resources.h"
#include "js.h"

#include <QFile>

// Has to live outside of any namespace.
static void initialiseResources() { Q_INIT_RESOURCE(flaci); }

namespace flaci {

QByteArray readResource(const QString &path)
{
    static const bool initialised = (initialiseResources(), true);
    Q_UNUSED(initialised)
    QFile file(QStringLiteral(":/flaci/") + path);
    if (!file.open(QIODevice::ReadOnly))
        throw Error(QStringLiteral("Missing resource: ") + path);
    return file.readAll();
}

} // namespace flaci
