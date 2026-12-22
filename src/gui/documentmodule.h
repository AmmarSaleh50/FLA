// Module with a card list of stored items and one tab per opened item.
#pragma once
#include "core/storage.h"
#include "module.h"
#include "theme.h"

#include <QHash>
#include <QPixmap>

class QLabel;
class QLineEdit;
class QMenu;
class QScrollArea;
class QStackedWidget;
class QTabBar;
class QTimer;
class QToolButton;

namespace flaci::gui {

/// Editor of one item, shown in a tab. Subclasses call store() to save their content.
class DocumentEditor : public QWidget {
    Q_OBJECT
public:
    DocumentEditor(const Item &item, const ItemStore &store, QWidget *parent = nullptr)
        : QWidget(parent), m_item(item), m_store(store) {}

    const Item &item() const { return m_item; }
    virtual void save() = 0;        ///< writes unsaved changes via store()
    virtual void activated() {}     ///< the tab becomes visible
    virtual void retranslate() {}

protected:
    void store() { m_store.update(m_item); }
    Item m_item;

private:
    friend class DocumentModule;
    ItemStore m_store;
};

class DocumentModule : public Module {
    Q_OBJECT
public:
    explicit DocumentModule(const ItemStore &store, QWidget *parent = nullptr);

    void activate() override;
    void openItem(const QString &itemId) override;
    bool importFile(const QString &path) override;
    void openShared(const Item &shared) override;
    void saveAll() override;
    void closeItems() override;
    void reopenItems(const QHash<QString, QString> &ids) override;
    void retranslate() override;

protected:
    // --- to be implemented by the modules ---
    virtual QString listTitle() const = 0;                        ///< e.g. T("KFGEDIT.MYGRAMMARS")
    virtual QString createHint() const = 0;                       ///< tool tip of the round button
    virtual DocumentEditor *createEditor(const Item &item) = 0;
    virtual QPixmap thumbnail(const Item &item, const QSize &size, qreal devicePixelRatio) = 0;
    virtual bool askNewItem(Item &item) = 0;                      ///< dialog; fills name, description, JSON
    virtual bool askChange(Item &item) = 0;                       ///< dialog for name and description
    virtual bool askDelete(const Item &item) = 0;
    virtual QString publishTitle() const = 0;                     ///< e.g. T("KFGEDIT.PUBLISHTO")
    virtual QString exportFileName(const Item &item) const = 0;   ///< e.g. "Grammar_<Name>.json"
    virtual QJsonObject exportItem(const Item &item) const = 0;
    virtual Item importItem(const QJsonObject &object) = 0;       ///< throws Error if invalid
    /// Other formats than JSON (AtoCC XML); return false if the data is not recognised.
    virtual bool importOther(const QByteArray &, Item &) { return false; }
    /// Called with the copy before a duplicate is stored, e.g. to clone referenced items.
    virtual void prepareDuplicate(Item &) {}
    virtual QString importFilter() const;
    /// Small text next to the name of a card, e.g. the type of an automaton.
    virtual QString cardBadge(const Item &) const { return {}; }

    ItemStore &itemStore() { return m_store; }
    void refreshList();
    DocumentEditor *currentEditor() const;
    const QList<DocumentEditor *> &editors() const { return m_editors; }

    void resizeEvent(QResizeEvent *event) override;

private:
    void rebuildCards();
    void layoutCards();
    QWidget *createCard(const Item &item);
    void selectTab(int index);
    void closeTab(int index);
    void createItem();
    void showCollection();
    void changePublication(const Item &item, bool published);
    void addServerActions(QMenu &menu, const Item &item);
    void download(const Item &item);

    ItemStore m_store;
    const ThemeColor &m_accent;
    QTabBar *m_tabs;
    QStackedWidget *m_pages;
    QScrollArea *m_scroll;
    QWidget *m_cardArea;
    QLineEdit *m_search;
    QToolButton *m_openButton;
    QToolButton *m_collectionButton;
    QToolButton *m_downloadButton;
    QToolButton *m_createButton;
    QTimer *m_searchTimer;
    QList<QWidget *> m_cards;
    QList<DocumentEditor *> m_editors; ///< editors[i] belongs to tab i + 1
    QStringList m_closedItems;
    QString m_closedCurrent;
};

} // namespace flaci::gui
