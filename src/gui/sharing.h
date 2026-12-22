// Dialogs for items at the FLACI server: public collection, publishing and web links.
#pragma once
#include "core/storage.h"
#include "core/api.h"

#include <QPixmap>
#include <functional>
#include <optional>

class QWidget;

namespace flaci::gui {

inline const QString WebsiteAddress = QStringLiteral("https://flaci.com/");

/// Address of an item stored at the server.
QString weblink(const QString &storageKey, const Item &item);
struct Weblink {
    QString storageKey;
    QString guid;
};
/// Recognises addresses such as https://flaci.com/A1234.
std::optional<Weblink> parseWeblink(const QString &address);
void showWeblink(QWidget *parent, const QString &address);

/// Loads the item with this GUID; throws Error.
Item loadShared(const QString &storageKey, const QString &guid);

struct CollectionChoice {
    std::optional<Item> item;
    QString address; ///< a web link entered instead of choosing an item
};
/// Shows the published items of a kind.
CollectionChoice askShared(QWidget *parent, const QString &storageKey,
                           const std::function<QPixmap(const Item &, const QSize &)> &thumbnail,
                           const std::function<QString(const Item &)> &badge);

/// Asks for the folder and publishes the item; false if cancelled. Errors are shown.
bool publish(QWidget *parent, const QString &title, const QString &storageKey, const Item &item);

} // namespace flaci::gui
