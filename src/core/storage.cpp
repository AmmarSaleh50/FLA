#include "storage.h"
#include "js.h"
#include "sync.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStandardPaths>

namespace flaci {

Storage &Storage::instance()
{
    static Storage storage;
    return storage;
}

void Storage::setFile(const QString &path)
{
    m_path = path;
    m_loaded = false;
}

void Storage::load() const
{
    if (m_loaded)
        return;
    m_loaded = true;
    m_values.clear();
    if (m_path.isEmpty())
        m_path = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/storage.json");
    QFile file(m_path);
    if (!file.open(QIODevice::ReadOnly))
        return;
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &error);
    file.close();
    if (error.error != QJsonParseError::NoError) {
        // never overwrite data that could not be read
        QFile::copy(m_path, m_path + QStringLiteral(".damaged-")
                        + QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMddHHmmss")));
        return;
    }
    const QJsonObject object = document.object();
    for (auto it = object.begin(); it != object.end(); ++it)
        m_values.insert(it.key(), it->toString());
}

QString Storage::value(const QString &key, const QString &fallback) const
{
    load();
    return m_values.value(key, fallback);
}

void Storage::setValue(const QString &key, const QString &value)
{
    load();
    if (m_values.contains(key) && m_values.value(key) == value)
        return;
    m_values.insert(key, value);
    QJsonObject object;
    for (auto it = m_values.cbegin(); it != m_values.cend(); ++it)
        object.insert(it.key(), it.value());
    QDir().mkpath(QFileInfo(m_path).absolutePath());
    QSaveFile file(m_path);
    if (!file.open(QIODevice::WriteOnly))
        throw Error(file.errorString());
    file.write(QJsonDocument(object).toJson());
    if (!file.commit())
        throw Error(file.errorString());
}

Item Item::fromJson(QJsonObject object)
{
    const auto take = [&object](const char *key) { return object.take(QLatin1String(key)).toVariant().toString(); };
    Item item;
    item.id = take("ID");
    item.name = take("Name");
    item.description = take("Description");
    item.json = take("JSON");
    item.changed = take("Changed");
    item.extra = object;
    return item;
}

QList<Item> ItemStore::items() const
{
    QList<Item> result;
    const QJsonArray array =
        QJsonDocument::fromJson(Storage::instance().value(m_key, QStringLiteral("[]")).toUtf8()).array();
    for (const QJsonValue &value : array)
        result.append(Item::fromJson(value.toObject()));
    std::stable_sort(result.begin(), result.end(),
                     [](const Item &a, const Item &b) { return a.changed > b.changed; });
    return result;
}

void ItemStore::write(const QList<Item> &items)
{
    QJsonArray array;
    for (const Item &item : items) {
        QJsonObject object = item.extra;
        object.insert(QStringLiteral("ID"), item.id);
        object.insert(QStringLiteral("Name"), item.name);
        object.insert(QStringLiteral("Description"), item.description);
        object.insert(QStringLiteral("JSON"), item.json);
        object.insert(QStringLiteral("Changed"), item.changed);
        array.append(object);
    }
    Storage::instance().setValue(m_key, QString::fromUtf8(QJsonDocument(array).toJson(QJsonDocument::Compact)));
}

bool ItemStore::find(const QString &id, Item &item) const
{
    for (const Item &candidate : items()) {
        if (candidate.id == id) {
            item = candidate;
            return true;
        }
    }
    return false;
}

static QString now() { return QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")); }

void ItemStore::put(const Item &item)
{
    QList<Item> all = items();
    all.removeIf([&item](const Item &existing) { return existing.id == item.id; });
    all.prepend(item);
    write(all);
}

Item ItemStore::add(Item item)
{
    if (const std::optional<Item> created = Sync::instance().create(m_key, item)) {
        put(*created);
        return *created;
    }
    // these belong to the item at the server it was copied from
    for (const char *field : {"GUID", "Owner", "Public", "PublishFolder"})
        item.extra.remove(QLatin1String(field));
    QList<Item> all = items();
    Item existing;
    do {
        item.id = QStringLiteral("local%1").arg(js::randomInt(99999999) + 1);
    } while (find(item.id, existing));
    item.changed = now();
    all.prepend(item);
    write(all);
    return item;
}

void ItemStore::update(Item item)
{
    QList<Item> all = items();
    for (Item &existing : all) {
        if (existing.id == item.id) {
            item.changed = now();
            existing = item;
            write(all);
            Sync::instance().changed(m_key, item.id);
            return;
        }
    }
}

void ItemStore::remove(const QString &id)
{
    QList<Item> all = items();
    if (all.removeIf([&id](const Item &item) { return item.id == id; }) > 0) {
        write(all);
        Sync::instance().removed(m_key, id);
    }
}

} // namespace flaci
