#include "diagramio.h"
#include "core/i18n.h"
#include "core/js.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <functional>

namespace flaci::tdiag {

namespace {

const QString SourceKey = QStringLiteral("source");

QJsonArray parseElements(const QString &json) { return QJsonDocument::fromJson(json.toUtf8()).array(); }
QString toText(const QJsonArray &array)
{
    return QString::fromUtf8(QJsonDocument(array).toJson(QJsonDocument::Compact));
}

QStringList usedCompilers(const QJsonArray &elements)
{
    QStringList ids;
    for (const QJsonValue &element : elements) {
        const QString type = element[QLatin1String("type")].toString();
        const QString source = element[SourceKey].toVariant().toString();
        if (!element[QLatin1String("preset")].toVariant().toBool() && !source.isEmpty() && !ids.contains(source)
            && (type == QLatin1String("compiler") || type == QLatin1String("interpreter")))
            ids.append(source);
    }
    return ids;
}

/// Exchanges the compiler ids; `newId` returns an empty string for missing compilers.
QJsonArray replaceCompilers(const QJsonArray &elements, const std::function<QString(const QString &)> &newId)
{
    QHash<QString, QString> ids;
    for (const QString &id : usedCompilers(elements))
        ids.insert(id, newId(id));
    QJsonArray result;
    for (const QJsonValue &value : elements) {
        QJsonObject element = value.toObject();
        const QString source = element.value(SourceKey).toVariant().toString();
        if (!element.value(QLatin1String("preset")).toVariant().toBool() && ids.contains(source))
            element.insert(SourceKey, ids.value(source));
        result.append(element);
    }
    return result;
}

} // namespace

QStringList usedCompilers(const QString &diagram) { return usedCompilers(parseElements(diagram)); }

QJsonObject exportDiagram(const Item &item, const CompilerLibrary &library)
{
    const QJsonArray elements = parseElements(item.json);
    QJsonArray compilers;
    for (const QString &id : usedCompilers(elements)) {
        const std::optional<Compiler> compiler = library.find(id);
        if (!compiler)
            continue;
        QJsonObject object{{QStringLiteral("id"), compiler->id},
                           {QStringLiteral("name"), compiler->name},
                           {QStringLiteral("type"), compiler->type},
                           {QStringLiteral("input"), compiler->inputLanguage},
                           {QStringLiteral("output"), compiler->outputLanguage},
                           {QStringLiteral("generator"), compiler->generator},
                           {QStringLiteral("LastInput"), compiler->lastInput},
                           {QStringLiteral("compiler"), QJsonDocument::fromJson(compiler->json.toUtf8()).object()}};
        if (!compiler->code.isEmpty())
            object.insert(QStringLiteral("jscode"), compiler->code);
        compilers.append(object);
    }
    return {{QStringLiteral("name"), item.name},
            {QStringLiteral("description"), item.description},
            {QStringLiteral("diagram"), elements},
            {QStringLiteral("compilers"), compilers}};
}

Item importDiagram(const QJsonObject &object, CompilerLibrary &library)
{
    if (!object.value(QLatin1String("diagram")).isArray())
        throw Error(T("ERRORS.NOVALIDDIAGRAMFILE"));
    const QJsonArray compilers = object.value(QLatin1String("compilers")).toArray();
    const auto store = [&](const QString &id) {
        for (const QJsonValue &value : compilers) {
            const auto text = [&value](const char *key) { return value[QLatin1String(key)].toVariant().toString(); };
            if (text("id") != id)
                continue;
            Compiler compiler;
            compiler.name = text("name");
            compiler.type = text("type");
            compiler.inputLanguage = text("input");
            compiler.outputLanguage = text("output");
            if (const QString generator = text("generator"); !generator.isEmpty())
                compiler.generator = generator;
            compiler.lastInput = text("LastInput");
            compiler.code = text("jscode");
            compiler.json = QString::fromUtf8(
                QJsonDocument(value[QLatin1String("compiler")].toObject()).toJson(QJsonDocument::Compact));
            return library.create(compiler).id;
        }
        return QString();
    };
    Item item;
    item.name = object.value(QLatin1String("name")).toString();
    item.description = object.value(QLatin1String("description")).toString();
    item.json = toText(replaceCompilers(object.value(QLatin1String("diagram")).toArray(), store));
    return item;
}

void cloneCompilers(Item &item, CompilerLibrary &library)
{
    item.json = toText(replaceCompilers(parseElements(item.json), [&library](const QString &id) {
        std::optional<Compiler> compiler = library.find(id);
        if (!compiler)
            compiler = CompilerLibrary::fetch(id); // used by a published diagram
        return compiler ? library.create(*compiler).id : QString();
    }));
}

} // namespace flaci::tdiag
