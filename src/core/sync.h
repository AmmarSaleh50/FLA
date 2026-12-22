// Keeps the stored items and the account at the server in step.
//
// Items are always stored locally first. New items get their id from the server if it can be reached and a local one
// otherwise; changes and deletions wait in the storage until the server has accepted them, so that nothing is lost
// without a connection.
#pragma once
#include "storage.h"

#include <QObject>
#include <QTimer>

namespace flaci {

/// Names of a kind of items at the server.
struct ServerNames {
    QString storageKey; ///< see ItemStore
    QString kind;       ///< "Automaton" as in "createAutomaton"
    QString item;       ///< field of the answers containing one item
    QString list;       ///< field of the answers containing all items
    QString folderType; ///< parameter of getPublicFolders
    QChar linkLetter;   ///< https://flaci.com/<letter><GUID>
};
const ServerNames &serverNames(const QString &storageKey);

/// Items created without a connection.
bool isLocalId(const QString &id);
/// Field of an answer as stored by ItemStore.
Item itemFromServer(const QJsonObject &object);

class Sync : public QObject {
    Q_OBJECT
public:
    using IdMap = QHash<QString, QString>;

    static Sync &instance();

    // --- used by ItemStore ---
    std::optional<Item> create(const QString &storageKey, const Item &item); ///< nothing if only stored locally
    void changed(const QString &storageKey, const QString &id);
    void removed(const QString &storageKey, const QString &id);

    static bool isPending(const QString &storageKey, const QString &id); ///< has changes to upload

    /// Uploads local items and changes, then loads the lists. Waits for the server; throws Error.
    /// Returns the new ids of items that were local. No item may be open in an editor.
    IdMap synchronize();
    void reload(const ItemStore &store); ///< loads one list; throws Error
    bool flush(int timeout);             ///< waits until all changes are uploaded; false if some are left
    /// Removes the items stored at the server. Those with changes that are not uploaded become local ones.
    /// Returns the new ids of the latter.
    IdMap detach();

private:
    explicit Sync(QObject *parent);
    void sendNext();

    struct Change {
        QString storageKey;
        QString id;
        bool operator==(const Change &) const = default;
    };
    QTimer m_timer;
    QList<Change> m_failed;  ///< refused by the server in this round
    std::optional<Change> m_sending;
    bool m_changedAgain = false; ///< the item has been changed while it was sent
};

} // namespace flaci
