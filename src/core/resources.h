#pragma once
#include <QByteArray>
#include <QString>

namespace flaci {

/// Contents of an embedded resource, e.g. readResource("tables/bnf.json").
QByteArray readResource(const QString &path);

} // namespace flaci
