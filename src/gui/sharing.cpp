#include "sharing.h"
#include "core/i18n.h"
#include "core/sync.h"
#include "dialogs.h"
#include "theme.h"

#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDialog>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QRegularExpression>
#include <QTimer>
#include <QVBoxLayout>

namespace flaci::gui {

namespace {

constexpr QSize ThumbnailSize(264, 170);

struct Folder {
    QString id;
    QString name;
};

QList<Folder> loadFolders(const QString &storageKey, bool all)
{
    Api::Parameters parameters{{QStringLiteral("type"), serverNames(storageKey).folderType}};
    if (all) // also those without published items
        parameters.insert(QStringLiteral("all"), QStringLiteral("1"));
    const QJsonObject answer = Api::instance().call(QStringLiteral("getPublicFolders"), parameters);
    QList<Folder> result;
    for (const QJsonValue &folder : answer.value(QLatin1String("folders")).toArray())
        result.append({folder[QLatin1String("ID")].toVariant().toString(), folder[QLatin1String("Name")].toString()});
    std::stable_sort(result.begin(), result.end(), [](const Folder &a, const Folder &b) {
        return QString::localeAwareCompare(a.name, b.name) < 0;
    });
    return result;
}

QList<Item> loadItems(const QString &storageKey, const Api::Parameters &parameters)
{
    const ServerNames &names = serverNames(storageKey);
    const QJsonObject answer = Api::instance().call(QStringLiteral("get%1s").arg(names.kind), parameters);
    QList<Item> result;
    for (const QJsonValue &item : answer.value(names.list).toArray())
        result.append(itemFromServer(item.toObject()));
    std::stable_sort(result.begin(), result.end(), [](const Item &a, const Item &b) {
        return QString::localeAwareCompare(a.name, b.name) < 0;
    });
    return result;
}

QLabel *title(const QString &text)
{
    auto *label = new QLabel(text);
    label->setTextFormat(Qt::PlainText);
    label->setStyleSheet(QStringLiteral("font-size: 18px; font-weight: bold;"));
    return label;
}

} // namespace

QString weblink(const QString &storageKey, const Item &item)
{
    return WebsiteAddress + serverNames(storageKey).linkLetter + item.guid();
}

std::optional<Weblink> parseWeblink(const QString &address)
{
    static const QRegularExpression pattern(
        QStringLiteral(R"(^(?:https?://)?(?:www\.)?flaci\.com/([AGT])([A-Za-z0-9]+)/?$)"));
    const QRegularExpressionMatch match = pattern.match(address.trimmed());
    if (!match.hasMatch())
        return {};
    const QChar letter = match.capturedView(1).front();
    const ItemStore store = letter == u'A' ? ItemStore::automata()
        : letter == u'G'                   ? ItemStore::grammars()
                                           : ItemStore::diagrams();
    return Weblink{store.key(), match.captured(2)};
}

void showWeblink(QWidget *parent, const QString &address)
{
    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("weblinkDialog"));
    dialog.setWindowTitle(T("MENULINK"));
    dialog.setMinimumWidth(380);
    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(24, 20, 24, 16);
    layout->setSpacing(12);
    layout->addWidget(title(T("WEBLINK")));
    auto *edit = new QLineEdit(address);
    edit->setReadOnly(true);
    edit->selectAll();
    layout->addWidget(edit);
    QPushButton *copy = textButton(T("COPYTOCLIPBOARD"));
    QObject::connect(copy, &QPushButton::clicked, &dialog, [&] {
        QApplication::clipboard()->setText(address);
        dialog.accept();
    });
    layout->addWidget(copy, 0, Qt::AlignRight);
    dialog.exec();
}

Item loadShared(const QString &storageKey, const QString &guid)
{
    QList<Item> items = loadItems(storageKey, {{QStringLiteral("GUID"), guid}});
    if (items.size() > 1) // the server has used some GUIDs more than once, the published item is meant
        items.removeIf([](const Item &item) { return item.extra.value(QLatin1String("Public")).toVariant().toInt() != 1; });
    if (items.size() != 1)
        throw Error(T("ERRORS.WEBLINKNOTFOUND"));
    return items.constFirst();
}

CollectionChoice askShared(QWidget *parent, const QString &storageKey,
                           const std::function<QPixmap(const Item &, const QSize &)> &thumbnail,
                           const std::function<QString(const Item &)> &badge)
{
    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("collectionDialog"));
    dialog.setWindowTitle(T("PUBLICCOLLECTION"));
    if (parent)
        dialog.resize(std::max(700, parent->width() * 8 / 10), std::max(480, parent->height() * 8 / 10));
    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(24, 20, 24, 16);
    layout->setSpacing(12);
    layout->addWidget(title(T("PUBLICCOLLECTION")));
    auto *message = new QLabel;
    message->setTextFormat(Qt::PlainText);
    message->setStyleSheet(QStringLiteral("color: red;"));
    message->hide();
    layout->addWidget(message);

    auto *row = new QHBoxLayout;
    layout->addLayout(row, 1);
    auto *folderList = new QListWidget;
    folderList->setObjectName(QStringLiteral("folders"));
    folderList->setFixedWidth(220);
    row->addWidget(folderList);
    auto *itemList = new QListWidget;
    itemList->setObjectName(QStringLiteral("items"));
    itemList->setViewMode(QListView::IconMode);
    itemList->setMovement(QListView::Static);
    itemList->setResizeMode(QListView::Adjust);
    itemList->setIconSize(ThumbnailSize);
    itemList->setGridSize(ThumbnailSize + QSize(20, 60));
    itemList->setWordWrap(true);
    itemList->setCursor(Qt::PointingHandCursor);
    row->addWidget(itemList, 1);

    CollectionChoice choice;
    auto *linkRow = new QHBoxLayout;
    linkRow->addWidget(new QLabel(T("WEBLINK")));
    auto *link = new QLineEdit;
    link->setObjectName(QStringLiteral("weblink"));
    link->setPlaceholderText(WebsiteAddress + QStringLiteral("..."));
    linkRow->addWidget(link, 1);
    QPushButton *open = textButton(T("MAKECOPY"));
    open->setObjectName(QStringLiteral("openWeblink"));
    open->setEnabled(false);
    open->setDefault(true);
    linkRow->addWidget(open);
    QPushButton *cancel = textButton(T("CANCEL"));
    cancel->setAutoDefault(false);
    linkRow->addWidget(cancel);
    layout->addLayout(linkRow);
    QObject::connect(link, &QLineEdit::textChanged, &dialog,
                     [=] { open->setEnabled(parseWeblink(link->text()).has_value()); });
    QObject::connect(open, &QPushButton::clicked, &dialog, [&, link] {
        choice.address = link->text().trimmed();
        dialog.accept();
    });
    QObject::connect(cancel, &QPushButton::clicked, &dialog, &QDialog::reject);

    QList<Folder> folders;
    QList<Item> items;
    const auto load = [&](const auto &action) {
        QApplication::setOverrideCursor(Qt::WaitCursor);
        QString error;
        try {
            action();
        } catch (const Error &problem) {
            error = problem.text;
        }
        QApplication::restoreOverrideCursor();
        message->setText(error);
        message->setVisible(!error.isEmpty());
    };
    QObject::connect(folderList, &QListWidget::currentRowChanged, &dialog, [&](int index) {
        if (index < 0)
            return;
        itemList->clear();
        items.clear();
        load([&] {
            items = loadItems(storageKey, {{QStringLiteral("public"), QStringLiteral("1")},
                                           {QStringLiteral("folderid"), folders.at(index).id}});
        });
        for (const Item &item : std::as_const(items)) {
            const QString kind = badge(item);
            auto *entry = new QListWidgetItem(kind.isEmpty() ? item.name : QStringLiteral("%1 (%2)").arg(item.name, kind));
            try {
                entry->setIcon(QIcon(thumbnail(item, ThumbnailSize)));
            } catch (const Error &) {
                // damaged content has no preview
            }
            if (!item.description.isEmpty())
                entry->setToolTip(item.description.toHtmlEscaped());
            itemList->addItem(entry);
        }
    });
    QObject::connect(itemList, &QListWidget::itemClicked, &dialog, [&](QListWidgetItem *entry) {
        choice.item = items.at(itemList->row(entry));
        dialog.accept();
    });
    QTimer::singleShot(0, &dialog, [&] {
        load([&] { folders = loadFolders(storageKey, false); });
        for (const Folder &folder : std::as_const(folders))
            folderList->addItem(folder.name);
        if (!folders.isEmpty())
            folderList->setCurrentRow(0);
    });
    if (dialog.exec() != QDialog::Accepted)
        return {};
    return choice;
}

bool publish(QWidget *parent, const QString &caption, const QString &storageKey, const Item &item)
{
    QList<Folder> folders;
    try {
        folders = loadFolders(storageKey, true);
    } catch (const Error &error) {
        showError(parent, error.text);
        return false;
    }
    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("publishDialog"));
    dialog.setWindowTitle(T("PUBLISH"));
    dialog.setMinimumWidth(380);
    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(24, 20, 24, 16);
    layout->setSpacing(12);
    layout->addWidget(title(caption + QLatin1Char(':')));
    auto *folder = new QComboBox;
    folder->addItem(T("NEWFOLDER"));
    for (const Folder &existing : std::as_const(folders))
        folder->addItem(existing.name, existing.id);
    folder->setCurrentIndex(folders.isEmpty() ? 0 : 1);
    layout->addWidget(folder);
    auto *name = new QLineEdit;
    name->setPlaceholderText(T("FOLDERNAME"));
    layout->addWidget(name);
    auto *row = new QHBoxLayout;
    row->addStretch();
    QPushButton *cancel = textButton(T("CANCEL"));
    cancel->setAutoDefault(false);
    QPushButton *ok = textButton(T("PUBLISH"), true);
    ok->setObjectName(QStringLiteral("ok"));
    row->addWidget(cancel);
    row->addWidget(ok);
    layout->addLayout(row);
    const auto update = [=] {
        name->setVisible(folder->currentIndex() == 0);
        ok->setEnabled(folder->currentIndex() > 0 || !name->text().trimmed().isEmpty());
    };
    QObject::connect(folder, &QComboBox::currentIndexChanged, &dialog, update);
    QObject::connect(name, &QLineEdit::textChanged, &dialog, update);
    update();
    QObject::connect(cancel, &QPushButton::clicked, &dialog, &QDialog::reject);
    QObject::connect(ok, &QPushButton::clicked, &dialog, [&] {
        Api::Parameters parameters{{QStringLiteral("id"), item.id}};
        if (folder->currentIndex() > 0)
            parameters.insert(QStringLiteral("folderid"), folder->currentData().toString());
        else
            parameters.insert(QStringLiteral("foldername"), name->text().trimmed());
        try {
            Api::instance().call(QStringLiteral("publish") + serverNames(storageKey).kind, parameters);
            dialog.accept();
        } catch (const Error &error) {
            showError(&dialog, error.text);
        }
    });
    return dialog.exec() == QDialog::Accepted;
}

} // namespace flaci::gui
