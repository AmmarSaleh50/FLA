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
#include <QSet>

namespace flaci {

namespace {

const QString PendingKey = QStringLiteral("pendingChanges");
const QString LocalPrefix = QStringLiteral("local");
constexpr int SendDelay = 500;
constexpr int RetryDelay = 60000;

/// {storageKey: {id: "save" | "delete"}}
QJsonObject pendingChanges()
{
    return QJsonDocument::fromJson(Storage::instance().value(PendingKey).toUtf8()).object();
}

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
    Api::Parameters result{{QStringLiteral("name"), item.name}, {QStringLiteral("JSON"), item.json}};
    const auto add = [&](const QString &parameter, const char *field) { result.insert(parameter, item.text(field)); };
    if (storageKey != ItemStore::compilers().key()) {
        result.insert(QStringLiteral("description"), item.description);
        if (const QString origin = item.text("CreatedFrom"); !origin.isEmpty())
            result.insert(QStringLiteral("CreatedFrom"), origin);
    }
    if (storageKey == ItemStore::automata().key()) {
        add(QStringLiteral("type"), "Type");
    } else if (storageKey == ItemStore::grammars().key()) {
        add(QStringLiteral("language"), "Language");
        add(QStringLiteral("GrammarText"), "GrammarText");
    } else if (storageKey == ItemStore::compilers().key()) {
        add(QStringLiteral("type"), "Type");
        add(QStringLiteral("input"), "InputLanguage");
        add(QStringLiteral("output"), "OutputLanguage");
        add(QStringLiteral("generator"), "Generator");
        add(QStringLiteral("jscode"), "codeParser");
        // the server uses both spellings
        add(QStringLiteral("LastInput"), "LastInput");
        add(QStringLiteral("lastinput"), "LastInput");
    }
    return result;
}

Item upload(const QString &storageKey, const Item &item)
{
    const ServerNames &names = serverNames(storageKey);
    const QJsonObject answer =
        Api::instance().call(QStringLiteral("create") + names.kind, parametersOf(storageKey, item));
    const Item created = itemFromServer(answer.value(names.item).toObject());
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

/// Exchanges ids of compilers in the elements of a diagram.
QString replaceSources(const QString &diagram, const Sync::IdMap &ids)
{
    QJsonArray elements = QJsonDocument::fromJson(diagram.toUtf8()).array();
    bool changed = false;
    for (QJsonValueRef value : elements) {
        QJsonObject element = value.toObject();
        const auto id = ids.constFind(element.value(QLatin1String("source")).toVariant().toString());
        if (id == ids.cend())
            continue;
        element.insert(QStringLiteral("source"), *id);
        value = element;
        changed = true;
    }
    return changed ? QString::fromUtf8(QJsonDocument(elements).toJson(QJsonDocument::Compact)) : diagram;
}

void replaceSourcesInDiagrams(const Sync::IdMap &ids)
{
    if (ids.isEmpty())
        return;
    ItemStore store = ItemStore::diagrams();
    QList<Item> diagrams = store.items();
    for (Item &diagram : diagrams) {
        const QString json = replaceSources(diagram.json, ids);
        if (json == diagram.json)
            continue;
        diagram.json = json;
        if (!isLocalId(diagram.id))
            setPending(store.key(), diagram.id, QStringLiteral("save"));
    }
    store.write(diagrams);
}

const QList<ItemStore> &listStores()
{
    static const QList<ItemStore> stores{ItemStore::automata(), ItemStore::grammars(), ItemStore::diagrams()};
    return stores;
}

} // namespace

const ServerNames &serverNames(const QString &storageKey)
{
    static const QList<ServerNames> all{
        {ItemStore::automata().key(), QStringLiteral("Automaton"), QStringLiteral("automaton"),
         QStringLiteral("automatons"), QStringLiteral("automaton"), u'A'},
        {ItemStore::grammars().key(), QStringLiteral("Grammar"), QStringLiteral("grammar"),
         QStringLiteral("grammars"), QStringLiteral("grammar"), u'G'},
        {ItemStore::diagrams().key(), QStringLiteral("TDiagram"), QStringLiteral("diagram"),
         QStringLiteral("diagrams"), QStringLiteral("diagram"), u'T'},
        {ItemStore::compilers().key(), QStringLiteral("Compiler"), QStringLiteral("compiler"), QString(), QString(),
         u'c'}};
    for (const ServerNames &names : all)
        if (names.storageKey == storageKey)
            return names;
    throw Error(storageKey);
}

bool isLocalId(const QString &id) { return id.isEmpty() || id.startsWith(LocalPrefix); }

Item itemFromServer(const QJsonObject &object)
{
    Item item = Item::fromJson(object);
    // the generated parser has another name in the answers
    if (const QString code = item.text("JSCode"); !code.isEmpty() && item.text("codeParser").isEmpty())
        item.setText("codeParser", code);
    item.extra.remove(QStringLiteral("JSCode"));
    return item;
}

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
    const QJsonObject all = pendingChanges();
    std::optional<Change> next;
    // compilers come before the diagrams using them
    for (auto store = all.begin(); store != all.end() && !next; ++store) {
        const QJsonObject items = store.value().toObject();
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
    return pendingChanges().isEmpty();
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
        if (const Item item = itemFromServer(value.toObject()); !isPending(store.key(), item.id))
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
            if (store.key() == ItemStore::compilers().key())
                replaceSourcesInDiagrams({{item->id, created.id}});
        }
    };
    uploadLocal(ItemStore::compilers());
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
    const auto keep = [&ids](const Item &item) {
        ids.insert(item.id, isLocalId(item.id) ? item.id : LocalPrefix + item.id);
    };
    const auto isUnsaved = [](const ItemStore &store, const Item &item) {
        return isLocalId(item.id) || isPending(store.key(), item.id);
    };
    QSet<QString> usedSources;
    for (const Item &diagram : ItemStore::diagrams().items())
        if (isUnsaved(ItemStore::diagrams(), diagram))
            for (const QJsonValue &element : QJsonDocument::fromJson(diagram.json.toUtf8()).array())
                usedSources.insert(element[QLatin1String("source")].toVariant().toString());

    const auto reduce = [&](ItemStore store, const QSet<QString> &used) {
        QList<Item> result;
        for (Item item : store.items()) {
            if (!isUnsaved(store, item) && !used.contains(item.id))
                continue;
            keep(item);
            item.id = ids.value(item.id);
            for (const char *field : {"GUID", "Owner", "Public", "PublishFolder"})
                item.extra.remove(QLatin1String(field));
            result.append(item);
        }
        store.write(result);
    };
    reduce(ItemStore::compilers(), usedSources);
    const IdMap compilers = ids;
    for (const ItemStore &store : listStores())
        reduce(store, {});
    replaceSourcesInDiagrams(compilers);
    Storage::instance().setValue(PendingKey, QString());
    m_timer.stop();
    m_failed.clear();
    return ids;
}

} // namespace flaci
