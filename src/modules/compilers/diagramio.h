// Exchange format of T-diagrams and copies of the compilers they use.
#pragma once
#include "compilerlibrary.h"

#include <QJsonObject>

namespace flaci::tdiag {

/// {"name", "description", "diagram": […], "compilers": […]}
QJsonObject exportDiagram(const Item &item, const CompilerLibrary &library);
/// Stores the contained compilers under new ids; throws Error if the file is invalid.
Item importDiagram(const QJsonObject &object, CompilerLibrary &library);
/// Replaces the compilers used by a diagram with copies.
/// Ids of the compilers used that are not predefined, without duplicates.
QStringList usedCompilers(const QString &diagram);
void cloneCompilers(Item &item, CompilerLibrary &library);

} // namespace flaci::tdiag
