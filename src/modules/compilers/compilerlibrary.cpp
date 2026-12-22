#include "compilerlibrary.h"
#include "core/account.h"
#include "core/api.h"
#include "core/sync.h"
#include "predefined_data.h"

#include <QJsonArray>
#include <QJsonDocument>

namespace flaci::tdiag {

namespace {

Compiler fromItem(const Item &item)
{
    Compiler compiler;
    compiler.id = item.id;
    compiler.name = item.name;
    compiler.json = item.json;
    compiler.type = item.text("Type");
    compiler.inputLanguage = item.text("InputLanguage");
    compiler.outputLanguage = item.text("OutputLanguage");
    if (const QString generator = item.text("Generator"); !generator.isEmpty())
        compiler.generator = generator;
    compiler.lastInput = item.text("LastInput");
    compiler.code = item.text("codeParser");
    if (compiler.code.isEmpty())
        compiler.code = item.text("JSCode");
    return compiler;
}

void toItem(const Compiler &compiler, Item &item)
{
    item.name = compiler.name;
    item.json = compiler.json.isEmpty() ? emptyDefinition() : compiler.json;
    item.setText("Type", compiler.type);
    item.setText("InputLanguage", compiler.inputLanguage);
    item.setText("OutputLanguage", compiler.outputLanguage);
    item.setText("Generator", compiler.generator);
    item.setText("LastInput", compiler.lastInput);
    item.setText("codeParser", compiler.code);
}

QList<Compiler> loadPresets()
{
    QByteArray data;
    for (const char *chunk : predefinedCompilerChunks())
        data += chunk;
    QList<Compiler> result;
    for (const QJsonValue &value : QJsonDocument::fromJson(data).array()) {
        const auto text = [&value](const char *key) { return value[QLatin1String(key)].toString(); };
        Compiler compiler;
        compiler.id = text("ID");
        compiler.name = text("Name");
        compiler.type = text("Type");
        compiler.inputLanguage = text("InputLanguage");
        compiler.outputLanguage = text("OutputLanguage");
        compiler.generator = QString();
        compiler.lastInput = text("LastInput");
        compiler.json = text("JSON");
        compiler.preset = true;
        result.append(compiler);
    }
    return result;
}

} // namespace

QString emptyDefinition()
{
    return QStringLiteral(
        R"({"lex":{"rules":[{"name":"IGNORE","expression":""}]}, "bnf":[{"name":"Start","rhs":[[[],""]]}]})");
}

const QList<Compiler> &CompilerLibrary::presets()
{
    static const QList<Compiler> presets = loadPresets();
    return presets;
}

std::optional<Compiler> CompilerLibrary::find(const QString &id) const
{
    if (id.isEmpty())
        return {};
    for (const Compiler &preset : presets())
        if (preset.id == id)
            return preset;
    Item item;
    if (m_store.find(id, item))
        return fromItem(item);
    return {};
}

std::optional<Compiler> CompilerLibrary::fetch(const QString &id)
{
    if (isLocalId(id) || !Api::instance().isEnabled())
        return {};
    std::optional<QJsonObject> answer;
    try {
        answer = Api::instance().call(QStringLiteral("getCompiler"), {{QStringLiteral("id"), id}});
    } catch (const ServerRefusal &) {
        return {};
    }
    return fromItem(itemFromServer(answer->value(QLatin1String("compiler")).toObject()));
}

void CompilerLibrary::refresh(const QStringList &ids)
{
    if (!Account::instance().isLoggedIn())
        return;
    for (const QString &id : ids) {
        if (isLocalId(id) || Sync::instance().isPending(m_store.key(), id))
            continue;
        try {
            const QJsonObject answer =
                Api::instance().call(QStringLiteral("getCompiler"), {{QStringLiteral("id"), id}});
            if (const Item item = itemFromServer(answer.value(QLatin1String("compiler")).toObject()); item.id == id)
                m_store.put(item);
        } catch (const ServerRefusal &) {
            continue; // deleted
        } catch (const Error &) {
            return; // no connection, the last known version is used
        }
    }
}

Compiler CompilerLibrary::create(Compiler compiler)
{
    compiler.preset = false;
    Item item;
    toItem(compiler, item);
    compiler.id = m_store.add(item).id;
    return compiler;
}

void CompilerLibrary::update(const Compiler &compiler)
{
    Item item;
    if (!m_store.find(compiler.id, item))
        return;
    toItem(compiler, item);
    m_store.update(item);
}

} // namespace flaci::tdiag
