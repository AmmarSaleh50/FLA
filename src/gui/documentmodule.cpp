#include "documentmodule.h"
#include "core/account.h"
#include "core/api.h"
#include "core/i18n.h"
#include "core/js.h"
#include "core/sync.h"
#include "chalk.h"
#include "dialogs.h"
#include "sharing.h"
#include "theme.h"

#include <QDateTime>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScrollArea>
#include <QStackedWidget>
#include <QTabBar>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <ranges>

namespace flaci::gui {

namespace {

/// "&" would mark a keyboard shortcut.
QString tabText(QString name) { return name.replace(QLatin1Char('&'), QLatin1String("&&")); }

constexpr int CardWidth = 280;
constexpr int CardHeight = 250;
constexpr int CardMargin = 22;
constexpr int CardRadius = 14;
constexpr int CardPadding = 10;

/// "vor 3 Stunden" / "3 hours ago", like moment.fromNow().
QString timeAgo(const QString &changed)
{
    const QDateTime time = QDateTime::fromString(changed, QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    if (!time.isValid())
        return changed;
    const bool german = I18n::instance().language() == QLatin1String("DE");
    const double minutes = double(time.secsTo(QDateTime::currentDateTime())) / 60;
    struct Unit { double minutes; double until; const char *de1, *de, *en1, *en; };
    static const Unit units[] = {
        {1, 45, "einer Minute", "Minuten", "a minute", "minutes"},
        {60, 22 * 60, "einer Stunde", "Stunden", "an hour", "hours"},
        {1440, 26 * 1440, "einem Tag", "Tagen", "a day", "days"},
        {1440 * 30.44, 11 * 30.44 * 1440, "einem Monat", "Monaten", "a month", "months"},
        {1440 * 365.25, 1e18, "einem Jahr", "Jahren", "a year", "years"},
    };
    if (minutes < 0.75)
        return german ? QStringLiteral("vor ein paar Sekunden") : QStringLiteral("a few seconds ago");
    for (const Unit &unit : units) {
        if (minutes >= unit.until)
            continue;
        const int count = std::max(1, qRound(minutes / unit.minutes));
        const QString text = count == 1
            ? QString::fromUtf8(german ? unit.de1 : unit.en1)
            : QStringLiteral("%1 %2").arg(count).arg(QString::fromUtf8(german ? unit.de : unit.en));
        return german ? QStringLiteral("vor ") + text : text + QStringLiteral(" ago");
    }
    return changed;
}

/// Shows the error of an action instead of ending the program.
template <typename Action> bool attempt(QWidget *parent, const Action &action)
{
    try {
        action();
        return true;
    } catch (const Error &error) {
        showError(parent, error.text);
        return false;
    }
}

class ClickLabel : public QLabel {
public:
    std::function<void()> clicked;
protected:
    void mouseReleaseEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton && rect().contains(event->pos()) && clicked)
            clicked();
    }
};

QPixmap rounded(const QPixmap &pixmap)
{
    QPixmap result(pixmap.size());
    result.setDevicePixelRatio(pixmap.devicePixelRatio());
    result.fill(Qt::transparent);
    QPainter painter(&result);
    painter.setRenderHint(QPainter::Antialiasing);
    QPainterPath shape;
    shape.addRoundedRect(QRectF(QPointF(), pixmap.deviceIndependentSize()), 8, 8);
    painter.setClipPath(shape);
    painter.drawPixmap(0, 0, pixmap);
    return result;
}

/// The first card is not drawn completely yet: a dashed state with a plus creates an item.
class CreateCard : public QToolButton {
public:
    CreateCard(const ThemeColor &accent, QWidget *parent) : QToolButton(parent), m_accent(accent)
    {
        setObjectName(QStringLiteral("create"));
        setFixedSize(CardWidth, CardHeight);
        setCursor(Qt::PointingHandCursor);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const bool active = underMouse() || hasFocus();
        const QColor accent = m_accent();
        QPainterPath framePath, statePath;
        framePath.addRoundedRect(QRectF(rect()).adjusted(3, 3, -3, -3), CardRadius, CardRadius);
        statePath.addEllipse(QPointF(CardWidth / 2.0, 100), 42, 42);
        const QPolygonF frame = handDrawn(framePath, 5, 1.2), state = handDrawn(statePath, 6, 1.4);
        QPen dashes = chalkPen(active ? accent : color::BorderStrong(), 2);
        dashes.setDashPattern({4, 4});
        painter.setPen(dashes);
        drawHandDrawn(painter, frame);
        if (active) {
            QColor fill = accent;
            fill.setAlpha(50);
            painter.setPen(Qt::NoPen);
            painter.setBrush(fill);
            painter.drawPolygon(state);
            painter.setBrush(Qt::NoBrush);
        }
        painter.setPen(chalkPen(accent, 3));
        drawHandDrawn(painter, state);
        const QPointF centre(CardWidth / 2.0, 100);
        painter.drawLine(centre - QPointF(14, 0), centre + QPointF(14, 0));
        painter.drawLine(centre - QPointF(0, 14), centre + QPointF(0, 14));
        painter.setPen(color::Text());
        painter.setFont(displayFont(18));
        painter.drawText(QRect(24, 160, CardWidth - 48, 66), Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, text());
    }

private:
    const ThemeColor &m_accent;
};

} // namespace

DocumentModule::DocumentModule(const ItemStore &store, QWidget *parent)
    : Module(parent), m_store(store),
      m_accent(m_store.key() == ItemStore::automata().key() ? color::Automata : color::Grammars)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto *bar = new QWidget;
    bar->setObjectName(QStringLiteral("tabRow"));
    setThemedStyle(bar, QStringLiteral("#tabRow { background: @Surface; border-bottom: 1px solid @Border; }"));
    auto *row = new QHBoxLayout(bar);
    row->setContentsMargins(12, 0, 12, 0);
    m_tabs = new QTabBar;
    m_tabs->setExpanding(false);
    m_tabs->setDrawBase(false);
    m_tabs->setUsesScrollButtons(true);
    m_tabs->addTab(QString());
    row->addWidget(m_tabs, 1);
    m_search = new QLineEdit;
    m_search->setFixedWidth(200);
    m_search->addAction(icon(fa::Search), QLineEdit::LeadingPosition);
    row->addWidget(m_search);
    m_downloadButton = iconButton(fa::Download, QString());
    row->addWidget(m_downloadButton);
    m_openButton = iconButton(fa::FolderOpen, QString());
    row->addWidget(m_openButton);
    m_collectionButton = iconButton(fa::Globe, QString());
    m_collectionButton->setObjectName(QStringLiteral("collection"));
    row->addWidget(m_collectionButton);
    layout->addWidget(bar);

    m_pages = new QStackedWidget;
    layout->addWidget(m_pages, 1);
    m_scroll = new QScrollArea;
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_cardArea = new QWidget;
    m_cardArea->setObjectName(QStringLiteral("cardArea"));
    setThemedStyle(m_scroll, QStringLiteral("QScrollArea, #cardArea { background: @Background; }"));
    m_scroll->setWidget(m_cardArea);
    m_pages->addWidget(m_scroll);
    m_createButton = new CreateCard(m_accent, m_cardArea);

    m_searchTimer = new QTimer(this);
    m_searchTimer->setSingleShot(true);
    m_searchTimer->setInterval(300);
    connect(m_searchTimer, &QTimer::timeout, this, &DocumentModule::rebuildCards);
    connect(m_search, &QLineEdit::textChanged, m_searchTimer, qOverload<>(&QTimer::start));
    connect(m_tabs, &QTabBar::currentChanged, this, &DocumentModule::selectTab);
    connect(m_createButton, &QToolButton::clicked, this, &DocumentModule::createItem);
    connect(m_collectionButton, &QToolButton::clicked, this, &DocumentModule::showCollection);
    connect(m_openButton, &QToolButton::clicked, this, [this] {
        const QString path = QFileDialog::getOpenFileName(this, T("OPENFILE"), QString(), importFilter());
        if (!path.isEmpty())
            importFile(path);
    });
    connect(m_downloadButton, &QToolButton::clicked, this, [this] {
        if (DocumentEditor *editor = currentEditor()) {
            editor->save();
            download(editor->item());
        }
    });
    selectTab(0);
}

void DocumentModule::createItem()
{
    Item item;
    if (askNewItem(item))
        attempt(this, [&] { openItem(m_store.add(item).id); });
}

void DocumentModule::showCollection()
{
    const CollectionChoice choice = askShared(
        this, m_store.key(),
        [this](const Item &item, const QSize &size) { return thumbnail(item, size, devicePixelRatioF()); },
        [this](const Item &item) { return cardBadge(item); });
    if (choice.item)
        openShared(*choice.item);
    else if (!choice.address.isEmpty())
        Navigator::instance().openWeblink(choice.address);
}

void DocumentModule::openShared(const Item &shared)
{
    Item existing;
    if (m_store.find(shared.id, existing)) { // the user's own item
        openItem(existing.id);
        return;
    }
    for (const Item &item : m_store.items()) {
        if (shared.guid().isEmpty() || item.text("CreatedFrom") != shared.guid())
            continue;
        if (confirm(this, T("HINT"), T("ASKMAKEANOTHERCOPY"), T("MAKEANOTHERCOPY"), T("USEEXISTINGCOPY")))
            break;
        openItem(item.id);
        return;
    }
    attempt(this, [&] {
        Item copy = shared;
        copy.setText("CreatedFrom", shared.guid());
        prepareDuplicate(copy);
        openItem(m_store.add(copy).id);
    });
}

void DocumentModule::changePublication(const Item &item, bool published)
{
    if (published) {
        if (!publish(this, publishTitle(), m_store.key(), item))
            return;
    } else if (!attempt(this, [&] {
                   Api::instance().call(QStringLiteral("unpublish") + serverNames(m_store.key()).kind,
                                        {{QStringLiteral("id"), item.id}});
               })) {
        return;
    }
    Item current;
    if (m_store.find(item.id, current)) {
        current.setText("Public", published ? QStringLiteral("1") : QStringLiteral("0"));
        m_store.put(current);
    }
    for (DocumentEditor *editor : std::as_const(m_editors))
        if (editor->item().id == item.id)
            editor->m_item.setText("Public", current.text("Public"));
    rebuildCards();
}

void DocumentModule::addServerActions(QMenu &menu, const Item &item)
{
    if (isLocalId(item.id))
        return;
    const auto current = [this, id = item.id] {
        Item result;
        m_store.find(id, result);
        return result;
    };
    if (Account::instance().isLoggedIn() && Account::instance().user().publisher) {
        const bool isPublic = item.extra.value(QLatin1String("Public")).toVariant().toInt() == 1;
        menu.addAction(icon(fa::Globe), isPublic ? T("MENUUNPUBLISH") : T("MENUPUBLISH"), this,
                       [this, current, isPublic] { changePublication(current(), !isPublic); });
    }
    if (!item.guid().isEmpty())
        menu.addAction(icon(fa::Link), T("MENULINK"), this,
                       [this, current] { showWeblink(this, weblink(m_store.key(), current())); });
}

void DocumentModule::closeItems()
{
    DocumentEditor *current = currentEditor();
    m_closedCurrent = current ? current->item().id : QString();
    m_closedItems.clear();
    for (const DocumentEditor *editor : std::as_const(m_editors))
        m_closedItems.append(editor->item().id);
    while (!m_editors.isEmpty())
        closeTab(int(m_editors.size()));
}

void DocumentModule::reopenItems(const QHash<QString, QString> &ids)
{
    rebuildCards();
    for (const QString &id : std::as_const(m_closedItems))
        openItem(ids.value(id, id));
    m_tabs->setCurrentIndex(0);
    const QString current = ids.value(m_closedCurrent, m_closedCurrent);
    for (const auto [i, editor] : std::views::enumerate(std::as_const(m_editors)))
        if (editor->item().id == current)
            m_tabs->setCurrentIndex(i + 1);
    m_closedItems.clear();
}

QString DocumentModule::importFilter() const { return QStringLiteral("JSON (*.json)"); }

DocumentEditor *DocumentModule::currentEditor() const { return m_editors.value(m_tabs->currentIndex() - 1); }

void DocumentModule::activate()
{
    retranslate();
    if (DocumentEditor *editor = currentEditor())
        editor->activated();
}

void DocumentModule::retranslate()
{
    m_tabs->setTabText(0, listTitle());
    m_search->setPlaceholderText(T("SEARCH"));
    m_openButton->setToolTip(T("OPENFILE"));
    m_downloadButton->setToolTip(T("MENUDOWNLOAD"));
    m_collectionButton->setToolTip(T("PUBLICCOLLECTION"));
    m_createButton->setText(createHint());
    for (DocumentEditor *editor : std::as_const(m_editors))
        editor->retranslate();
    rebuildCards();
}

void DocumentModule::saveAll()
{
    for (DocumentEditor *editor : std::as_const(m_editors))
        editor->save();
}

void DocumentModule::openItem(const QString &itemId)
{
    for (const auto [i, editor] : std::views::enumerate(std::as_const(m_editors))) {
        if (editor->item().id == itemId) {
            m_tabs->setCurrentIndex(i + 1);
            return;
        }
    }
    Item item;
    if (!m_store.find(itemId, item))
        return;
    DocumentEditor *editor = nullptr;
    try {
        editor = createEditor(item);
    } catch (const Error &error) {
        showError(this, error.text);
        return;
    }
    m_editors.append(editor);
    m_pages->addWidget(editor);
    const int index = m_tabs->addTab(tabText(item.name));
    QToolButton *close = iconButton(fa::Times, QString());
    close->setIconSize({12, 12});
    connect(close, &QToolButton::clicked, this, [this, editor] { closeTab(int(m_editors.indexOf(editor)) + 1); });
    m_tabs->setTabButton(index, QTabBar::RightSide, close);
    m_tabs->setCurrentIndex(index);
}

void DocumentModule::selectTab(int index)
{
    if (index < 0)
        return;
    const bool list = index == 0;
    m_search->setVisible(list);
    m_downloadButton->setVisible(!list);
    if (list) {
        if (!m_editors.isEmpty()) {
            saveAll(); // the cards show the current state
            rebuildCards();
        }
        m_pages->setCurrentWidget(m_scroll);
    } else if (DocumentEditor *editor = m_editors.value(index - 1)) {
        m_pages->setCurrentWidget(editor);
        editor->activated();
        editor->setFocus();
    }
}

void DocumentModule::closeTab(int index)
{
    DocumentEditor *editor = m_editors.value(index - 1);
    if (!editor)
        return;
    editor->save();
    m_editors.removeAt(index - 1);
    m_pages->removeWidget(editor);
    editor->deleteLater();
    m_tabs->removeTab(index);
}

void DocumentModule::download(const Item &item)
{
    saveFile(this, fileNameFor(exportFileName(item)), QStringLiteral("JSON (*.json)"),
             QJsonDocument(exportItem(item)).toJson());
}

bool DocumentModule::importFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        showError(this, file.errorString());
        return false;
    }
    const QByteArray data = file.readAll();
    try {
        Item item;
        if (!importOther(data, item)) {
            const QJsonDocument document = QJsonDocument::fromJson(data);
            if (!document.isObject())
                throw Error(T("ERRORS.FILEREADERROR"));
            item = importItem(document.object());
        }
        openItem(m_store.add(item).id);
        return true;
    } catch (const Error &error) {
        showError(this, error.text);
        return false;
    }
}

void DocumentModule::refreshList() { rebuildCards(); }

void DocumentModule::rebuildCards()
{
    for (QWidget *card : std::as_const(m_cards))
        card->deleteLater();
    m_cards.clear();
    const QString term = m_search->text().trimmed();
    for (const Item &item : m_store.items()) {
        if (!term.isEmpty() && !item.name.contains(term, Qt::CaseInsensitive)
            && !item.description.contains(term, Qt::CaseInsensitive))
            continue;
        QWidget *card = createCard(item);
        card->show();
        m_cards.append(card);
    }
    layoutCards();
}

QWidget *DocumentModule::createCard(const Item &item)
{
    auto *card = new QFrame(m_cardArea);
    card->setObjectName(QStringLiteral("card"));
    card->setFixedSize(CardWidth, CardHeight);
    setThemedStyle(card, QStringLiteral("#card { background: @Surface; border: 2px solid @Border; border-radius: 14px; }"
                                       "#card:hover { border-color: %1; }")
                             .arg(m_store.key() == ItemStore::automata().key() ? QStringLiteral("@Automata")
                                                                               : QStringLiteral("@Grammars")));

    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(CardPadding, CardPadding, CardPadding, 10);
    layout->setSpacing(4);
    auto *head = new QHBoxLayout;
    auto *name = new QLabel;
    name->setTextFormat(Qt::PlainText);
    setThemedStyle(name, QStringLiteral("font-family: @DisplayFont; font-size: 17px;"));
    name->ensurePolished();
    const QString badge = cardBadge(item);
    name->setText(QFontMetrics(displayFont(17)).elidedText(item.name, Qt::ElideRight, badge.isEmpty() ? 200 : 140));
    name->setToolTip(item.name.toHtmlEscaped());
    head->addWidget(name, 1);
    if (!badge.isEmpty()) {
        auto *label = new QLabel(badge);
        setThemedStyle(label, QStringLiteral("color: @Text; background: @SurfaceDim; border-radius: 6px; padding: 2px 7px;"
                                             "font-family: @MonoFont; font-size: 12px;"));
        head->addWidget(label);
    }
    QToolButton *menuButton = iconButton(fa::Bars, QString());
    menuButton->setIconSize({16, 16});
    menuButton->setPopupMode(QToolButton::InstantPopup);
    auto *menu = new QMenu(menuButton);
    const QString id = item.id;
    // actions reload the item because an open editor may have changed it
    const auto withItem = [this, id](auto action) {
        return [this, id, action] {
            Item current;
            if (m_store.find(id, current))
                action(current);
        };
    };
    menu->addAction(icon(fa::Pencil), T("MENUCHANGE"), this, withItem([this](Item current) {
        if (!askChange(current))
            return;
        m_store.update(current);
        for (const auto [i, editor] : std::views::enumerate(std::as_const(m_editors))) {
            if (editor->item().id == current.id) {
                editor->m_item.name = current.name;
                editor->m_item.description = current.description;
                m_tabs->setTabText(i + 1, tabText(current.name));
            }
        }
        rebuildCards();
    }));
    menu->addAction(icon(fa::Copy), T("MENUDUPLICATE"), this, withItem([this](Item current) {
        current.name += QStringLiteral(" (2)");
        current.setText("CreatedFrom", current.guid());
        attempt(this, [&] {
            prepareDuplicate(current);
            m_store.add(current);
        });
        rebuildCards();
    }));
    menu->addAction(icon(fa::Download), T("MENUDOWNLOAD"), this,
                    withItem([this](const Item &current) { download(current); }));
    addServerActions(*menu, item);
    menu->addAction(icon(fa::Trash), T("MENUDELETE"), this, withItem([this](const Item &current) {
        if (!askDelete(current))
            return;
        for (int i = int(m_editors.size()) - 1; i >= 0; --i)
            if (m_editors[i]->item().id == current.id)
                closeTab(i + 1);
        m_store.remove(current.id);
        rebuildCards();
    }));
    menuButton->setMenu(menu);
    head->addWidget(menuButton);
    layout->addLayout(head);

    auto *changed = new QLabel(T("LASTCHANGE") + QStringLiteral(": ") + timeAgo(item.changed));
    setThemedStyle(changed, QStringLiteral("font-size: 12px; color: @Caption;"));
    layout->addWidget(changed);

    auto *image = new ClickLabel;
    image->setCursor(Qt::PointingHandCursor);
    const QSize size(CardWidth - 2 * CardPadding, item.description.isEmpty() ? 174 : 150);
    image->setFixedSize(size);
    try {
        image->setPixmap(rounded(thumbnail(item, size, devicePixelRatioF())));
    } catch (const Error &) {
        // damaged content: leave the preview empty, opening it reports the problem
    }
    image->clicked = [this, id] { openItem(id); };
    layout->addWidget(image);
    if (!item.description.isEmpty()) {
        auto *description = new QLabel;
        description->setTextFormat(Qt::PlainText);
        description->setText(QFontMetrics(description->font())
                                 .elidedText(item.description.simplified(), Qt::ElideRight, size.width()));
        layout->addWidget(description);
    }
    layout->addStretch();
    return card;
}

void DocumentModule::layoutCards()
{
    const int width = std::max(CardWidth + 2 * CardMargin, m_scroll->viewport()->width());
    const int columns = std::max(1, (width - CardMargin) / (CardWidth + CardMargin));
    QList<QWidget *> cards{m_createButton};
    cards += m_cards;
    for (const auto [i, card] : std::views::enumerate(std::as_const(cards)))
        card->move(CardMargin + i % columns * (CardWidth + CardMargin),
                   CardMargin + i / columns * (CardHeight + CardMargin));
    const int rows = int((cards.size() + columns - 1) / columns);
    m_cardArea->resize(width, std::max(m_scroll->viewport()->height(), CardMargin + rows * (CardHeight + CardMargin)));
}

void DocumentModule::resizeEvent(QResizeEvent *event)
{
    Module::resizeEvent(event);
    QTimer::singleShot(0, this, &DocumentModule::layoutCards);
}

} // namespace flaci::gui
