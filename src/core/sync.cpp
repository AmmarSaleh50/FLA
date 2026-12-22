#include "sync.h"
#include "account.h"
#include "api.h"
#include "js.h"

#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPointer>
#include <algorithm>

namespace flaci {

namespace {

const QString PendingKey = QStringLiteral("pendingChanges");
const QString LocalPrefix = QStringLiteral("local");
constexpr int SendDelay = 500;
constexpr int RetryDelay = 60000;

/// {storageKey: {id: "save" | "delete"}}. FLACI uses the same storage, so there may be other kinds of items in it.
QJsonObject pendingChanges()
{
    return QJsonDocument::fromJson(Storage::instance().value(PendingKey).toUtf8()).object();
}

QJsonObject pendingChanges(const ItemStore &store) { return pendingChanges().value(store.key()).toObject(); }

void setPending(const QString &storageKey, const QString &id, const QString &action)
{
    QJsonObject all = pendingChanges();
    QJsonObject items = all.value(storageKey).toObject();
    if (action.isEmpty())
        items.remove(id);
    else
        items.insert(id, action);
    if (items.isEmpty())
        all.remove(storageKey);
    else
        all.insert(storageKey, items);
    Storage::instance().setValue(
        PendingKey, all.isEmpty() ? QString() : QString::fromUtf8(QJsonDocument(all).toJson(QJsonDocument::Compact)));
}

QString pendingAction(const QString &storageKey, const QString &id)
{
    return pendingChanges().value(storageKey).toObject().value(id).toString();
}

Api::Parameters parametersOf(const QString &storageKey, const Item &item)
{
    Api::Parameters result{{QStringLiteral("name"), item.name},
                           {QStringLiteral("description"), item.description},
                           {QStringLiteral("JSON"), item.json}};
    const auto add = [&](const QString &parameter, const char *field) { result.insert(parameter, item.text(field)); };
    if (const QString origin = item.text("CreatedFrom"); !origin.isEmpty())
        result.insert(QStringLiteral("CreatedFrom"), origin);
    if (storageKey == ItemStore::automata().key()) {
        add(QStringLiteral("type"), "Type");
    } else {
        add(QStringLiteral("language"), "Language");
        add(QStringLiteral("GrammarText"), "GrammarText");
    }
    return result;
}

Item upload(const QString &storageKey, const Item &item)
{
    const ServerNames &names = serverNames(storageKey);
    const QJsonObject answer =
        Api::instance().call(QStringLiteral("create") + names.kind, parametersOf(storageKey, item));
    const Item created = Item::fromJson(answer.value(names.item).toObject());
    if (created.id.isEmpty())
        throw Error(Api::errorText({}));
    // the answer may be incomplete, the content is known
    Item result = item;
    result.id = created.id;
    if (!created.changed.isEmpty())
        result.changed = created.changed;
    for (const char *field : {"GUID", "Owner", "Public", "PublishFolder"}) {
        const QString name = QString::fromLatin1(field);
        if (created.extra.contains(name))
            result.extra.insert(name, created.extra.value(name));
        else
            result.extra.remove(name);
    }
    return result;
}

const QList<ItemStore> &listStores()
{
    static const QList<ItemStore> stores{ItemStore::automata(), ItemStore::grammars()};
    return stores;
}

} // namespace

const ServerNames &serverNames(const QString &storageKey)
{
    static const QList<ServerNames> all{
        {ItemStore::automata().key(), QStringLiteral("Automaton"), QStringLiteral("automaton"),
         QStringLiteral("automatons"), QStringLiteral("automaton"), u'A'},
        {ItemStore::grammars().key(), QStringLiteral("Grammar"), QStringLiteral("grammar"),
         QStringLiteral("grammars"), QStringLiteral("grammar"), u'G'}};
    for (const ServerNames &names : all)
        if (names.storageKey == storageKey)
            return names;
    throw Error(storageKey);
}

bool isLocalId(const QString &id) { return id.isEmpty() || id.startsWith(LocalPrefix); }

Sync &Sync::instance()
{
    static QPointer<Sync> sync;
    if (!sync)
        sync = new Sync(QCoreApplication::instance());
    return *sync;
}

Sync::Sync(QObject *parent) : QObject(parent)
{
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, [this] {
        m_failed.clear();
        sendNext();
    });
}

std::optional<Item> Sync::create(const QString &storageKey, const Item &item)
{
    if (!Account::instance().isLoggedIn())
        return {};
    try {
        return upload(storageKey, item);
    } catch (const Error &) {
        return {}; // stored locally and uploaded with the next synchronisation
    }
}

bool Sync::isPending(const QString &storageKey, const QString &id)
{
    return !pendingAction(storageKey, id).isEmpty();
}

void Sync::changed(const QString &storageKey, const QString &id)
{
    if (isLocalId(id) || !Account::exists())
        return;
    if (m_sending == Change{storageKey, id})
        m_changedAgain = true;
    setPending(storageKey, id, QStringLiteral("save"));
    m_timer.start(SendDelay);
}

void Sync::removed(const QString &storageKey, const QString &id)
{
    if (isLocalId(id) || !Account::exists())
        return;
    if (m_sending == Change{storageKey, id})
        m_changedAgain = true;
    setPending(storageKey, id, QStringLiteral("delete"));
    m_timer.start(SendDelay);
}

void Sync::sendNext()
{
    if (m_sending || !Account::instance().isLoggedIn())
        return;
    std::optional<Change> next;
    for (const ItemStore &store : listStores()) {
        const QJsonObject items = pendingChanges(store);
        for (auto item = items.begin(); item != items.end() && !next; ++item)
            if (const Change change{store.key(), item.key()}; !m_failed.contains(change))
                next = change;
    }
    if (!next)
        return;

    const bool remove = pendingAction(next->storageKey, next->id) == QLatin1String("delete");
    Api::Parameters parameters;
    if (!remove) {
        Item item;
        if (!ItemStore(next->storageKey).find(next->id, item)) {
            setPending(next->storageKey, next->id, QString());
            sendNext();
            return;
        }
        parameters = parametersOf(next->storageKey, item);
    }
    parameters.insert(QStringLiteral("id"), next->id);
    m_sending = next;
    m_changedAgain = false;
    const QString function = (remove ? QStringLiteral("delete") : QStringLiteral("save"))
        + serverNames(next->storageKey).kind;
    Api::instance().send(function, parameters, [this, remove](const std::optional<QJsonObject> &answer) {
        const Change sent = *m_sending;
        m_sending.reset();
        if (!answer) {
            m_failed.append(sent);
            m_timer.start(RetryDelay);
            return;
        }
        // an item that cannot be deleted does not belong to the account any more
        if (Api::isOk(*answer) || remove) {
            if (!m_changedAgain)
                setPending(sent.storageKey, sent.id, QString());
        } else {
            m_failed.append(sent);
        }
        sendNext();
    });
}

bool Sync::flush(int timeout)
{
    m_timer.stop();
    m_failed.clear();
    sendNext();
    const QDeadlineTimer deadline(timeout);
    while (m_sending && !deadline.hasExpired())
        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents | QEventLoop::WaitForMoreEvents, 50);
    return std::ranges::all_of(listStores(), [](const ItemStore &store) { return pendingChanges(store).isEmpty(); });
}

void Sync::reload(const ItemStore &store)
{
    const ServerNames &names = serverNames(store.key());
    const QJsonObject answer = Api::instance().call(QStringLiteral("get%1s").arg(names.kind),
                                                    {{names.list, QStringLiteral("[]")}});
    if (!answer.value(names.list).isArray())
        throw Error(Api::errorText({}));
    QList<Item> result;
    // everything the server does not know yet has to survive
    for (const Item &item : store.items())
        if (isLocalId(item.id) || isPending(store.key(), item.id))
            result.append(item);
    for (const QJsonValue &value : answer.value(names.list).toArray())
        if (const Item item = Item::fromJson(value.toObject()); !isPending(store.key(), item.id))
            result.append(item);
    ItemStore(store).write(result);
}

Sync::IdMap Sync::synchronize()
{
    if (!Account::instance().isLoggedIn())
        return {};
    IdMap ids;
    const auto uploadLocal = [&ids](ItemStore store) {
        const QList<Item> items = store.items();
        // the oldest one first
        for (auto item = items.crbegin(); item != items.crend(); ++item) {
            if (!isLocalId(item->id))
                continue;
            const Item created = upload(store.key(), *item);
            ids.insert(item->id, created.id);
            QList<Item> all = store.items();
            for (Item &existing : all)
                if (existing.id == item->id)
                    existing = created;
            store.write(all);
        }
    };
    for (const ItemStore &store : listStores())
        uploadLocal(store);
    flush(30000);
    for (const ItemStore &store : listStores())
        reload(store);
    return ids;
}

Sync::IdMap Sync::detach()
{
    IdMap ids;
    for (ItemStore store : listStores()) {
        QList<Item> unsaved;
        for (Item item : store.items()) {
            if (!isLocalId(item.id) && !isPending(store.key(), item.id))
                continue;
            const QString id = isLocalId(item.id) ? item.id : LocalPrefix + item.id;
            ids.insert(item.id, id);
            setPending(store.key(), item.id, QString());
            item.id = id;
            for (const char *field : {"GUID", "Owner", "Public", "PublishFolder"})
                item.extra.remove(QLatin1String(field));
            unsaved.append(item);
        }
        store.write(unsaved);
        for (const QString &deleted : pendingChanges(store).keys())
            setPending(store.key(), deleted, QString());
    }
    m_timer.stop();
    m_failed.clear();
    return ids;
}

} // namespace flaci
