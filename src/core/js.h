// Small helpers reproducing JavaScript semantics the original algorithms rely on.
#pragma once
#include <QList>
#include <QString>
#include <QStringList>
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace flaci {

/// Thrown where the original JavaScript would raise an exception.
class Error : public std::runtime_error {
public:
    explicit Error(const QString &message) : std::runtime_error(message.toStdString()), text(message) {}
    QString text;
};

namespace js {

double random();              ///< Math.random()
int randomInt(int bound);     ///< Math.floor(Math.random() * bound)
void seed(quint32 value);     ///< makes random() reproducible (used by the tests)

/// Shortest round-trip decimal notation, like Number.prototype.toString.
QString number(double value);
/// Math.round semantics (halves are rounded towards +infinity).
double round(double value);
/// value.toFixed(2) converted back to a number.
double fixed2(double value);

/// Array.prototype.sort() on strings (UTF-16 order, stable).
void sort(QStringList &list);

/// Property enumeration order of a plain object: integer keys ascending, then insertion order.
QStringList objectKeyOrder(const QStringList &insertionOrder);

/// String.prototype.replace with a string pattern: only the first occurrence is replaced.
QString replaceFirst(QString text, const QString &pattern, const QString &replacement);

QString escapeRegExp(const QString &text);

} // namespace js

/// Insertion ordered map with JavaScript Map semantics.
template <typename K, typename V>
class OrderedMap {
public:
    using Item = std::pair<K, V>;

    V *find(const K &key)
    {
        for (Item &item : m_items)
            if (item.first == key)
                return &item.second;
        return nullptr;
    }
    const V *find(const K &key) const
    {
        for (const Item &item : m_items)
            if (item.first == key)
                return &item.second;
        return nullptr;
    }
    bool contains(const K &key) const { return find(key) != nullptr; }
    void set(const K &key, const V &value)
    {
        if (V *existing = find(key))
            *existing = value;
        else
            m_items.append({key, value});
    }
    void remove(const K &key)
    {
        for (qsizetype i = 0; i < m_items.size(); ++i) {
            if (m_items[i].first == key) {
                m_items.removeAt(i);
                return;
            }
        }
    }
    qsizetype size() const { return m_items.size(); }
    bool isEmpty() const { return m_items.isEmpty(); }
    /// Snapshot of the values, safe to iterate while the map is modified.
    QList<V> values() const
    {
        QList<V> result;
        result.reserve(m_items.size());
        for (const Item &item : m_items)
            result.append(item.second);
        return result;
    }
    const QList<Item> &items() const { return m_items; }

private:
    QList<Item> m_items;
};

} // namespace flaci
