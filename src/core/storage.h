// Persistent key/value store using the localStorage keys and record format of the original.
#pragma once
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QString>

namespace flaci {

class Storage {
public:
    static Storage &instance();

    /// Uses another file (tests, --storage option). Call before anything is read.
    void setFile(const QString &path);
    QString value(const QString &key, const QString &fallback = {}) const;
    void setValue(const QString &key, const QString &value);

private:
    Storage() = default;
    void load() const;
    mutable bool m_loaded = false;
    mutable QString m_path;
    mutable QHash<QString, QString> m_values;
};

/// A saved automaton, grammar, diagram or compiler.
struct Item {
    QString id;
    QString name;
    QString description;
    QString json;    ///< content as JSON text
    QString changed; ///< "YYYY-MM-DD HH:MM:SS", set by the store
    QJsonObject extra; ///< all other fields, e.g. "Type", "Language", "GrammarText", "CreatedFrom"

    static Item fromJson(QJsonObject object);

    QString guid() const { return text("GUID"); } ///< only set by the server
    QString text(const char *field) const { return extra.value(QLatin1String(field)).toString(); }
    void setText(const char *field, const QString &value) { extra.insert(QLatin1String(field), value); }
};

/// List of items stored under one key. Reads and writes the storage on every call.
class ItemStore {
public:
    explicit ItemStore(const QString &key) : m_key(key) {}
    static ItemStore automata() { return ItemStore(QStringLiteral("localAutomatons")); }
    static ItemStore grammars() { return ItemStore(QStringLiteral("localGrammars")); }
    static ItemStore diagrams() { return ItemStore(QStringLiteral("localTDiagrams")); }
    static ItemStore compilers() { return ItemStore(QStringLiteral("localCompilers")); }

    QList<Item> items() const; ///< most recently changed first
    bool find(const QString &id, Item &item) const;
    Item add(Item item);       ///< assigns id and change date
    void update(Item item);    ///< replaces the item with the same id and touches the change date
    void remove(const QString &id);

    const QString &key() const { return m_key; }
    void put(const Item &item);              ///< inserts or replaces the item without telling the server
    void write(const QList<Item> &items);    ///< replaces everything without telling the server

private:
    QString m_key;
};

} // namespace flaci
