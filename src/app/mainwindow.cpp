#include "mainwindow.h"
#include "accountdialogs.h"
#include "core/account.h"
#include "core/api.h"
#include "core/i18n.h"
#include "core/sync.h"
#include "gui/dialogs.h"
#include "gui/sharing.h"
#include "gui/theme.h"
#include "moduleicons.h"
#include "translationdialog.h"

#include <QApplication>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QGraphicsDropShadowEffect>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QScrollArea>
#include <QStackedWidget>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

namespace flaci::gui {

namespace {

constexpr ModuleId AllModules[] = {ModuleId::Home,     ModuleId::Languages, ModuleId::RegExp,
                                   ModuleId::Grammars, ModuleId::Automata,  ModuleId::Compilers};

constexpr char16_t InfoCircle = 0xf05a;
constexpr char16_t Book = 0xf02d;
constexpr int TilesPerRow = 3;
constexpr int SynchronizeRetry = 500;
constexpr int LogoutTimeout = 15000;
constexpr int QuitTimeout = 5000;

class HomePage : public Module {
public:
    explicit HomePage(QWidget *parent) : Module(parent)
    {
        auto *rows = new QVBoxLayout(this);
        rows->setSpacing(24);
        rows->setAlignment(Qt::AlignCenter);
        QHBoxLayout *row = nullptr;
        for (ModuleId id : AllModules) {
            if (id == ModuleId::Home)
                continue;
            auto *button = new QToolButton;
            button->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
            button->setIcon(moduleIcon(id));
            button->setIconSize({80, 80});
            button->setFixedSize(280, 160);
            button->setCursor(Qt::PointingHandCursor);
            setThemedStyle(button, QStringLiteral(
                "QToolButton { background: @Surface; border-radius: 0; font-weight: bold; padding: 12px; }"
                "QToolButton:hover { background: @SurfaceHover; }"));
            auto *shadow = new QGraphicsDropShadowEffect(button);
            shadow->setBlurRadius(12);
            shadow->setOffset(0, 2);
            shadow->setColor(QColor(0, 0, 0, 80));
            button->setGraphicsEffect(shadow);
            connect(button, &QToolButton::clicked, this, [id] { Navigator::instance().open(id); });
            if (!row || row->count() == TilesPerRow) {
                row = new QHBoxLayout;
                row->setSpacing(24);
                row->setAlignment(Qt::AlignCenter); // the last row may be shorter
                rows->addLayout(row);
            }
            row->addWidget(button);
            m_buttons.insert(id, button);
        }
        HomePage::retranslate();
    }
    void retranslate() override
    {
        for (auto it = m_buttons.cbegin(); it != m_buttons.cend(); ++it)
            it.value()->setText(moduleTitle(it.key()));
        m_buttons[ModuleId::Compilers]->setToolTip(CompilersWebsite);
    }

private:
    QMap<ModuleId, QToolButton *> m_buttons;
};

Module *createModule(ModuleId id, QWidget *parent)
{
    switch (id) {
    case ModuleId::Home: return new HomePage(parent);
#ifdef FLACI_HAS_LANGUAGES
    case ModuleId::Languages: return createLanguagesModule(parent);
#endif
#ifdef FLACI_HAS_REGEXP
    case ModuleId::RegExp: return createRegExpModule(parent);
#endif
#ifdef FLACI_HAS_GRAMMARS
    case ModuleId::Grammars: return createGrammarsModule(parent);
#endif
#ifdef FLACI_HAS_AUTOMATA
    case ModuleId::Automata: return createAutomataModule(parent);
#endif
    default: return new Module(parent); // not part of this build
    }
}

} // namespace

MainWindow::MainWindow()
{
    resize(1200, 800);
    setWindowTitle(QStringLiteral("FLA"));
    auto *central = new QWidget;
    auto *layout = new QVBoxLayout(central);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(createHeader());
    m_stack = new QStackedWidget;
    layout->addWidget(m_stack, 1);
    setCentralWidget(central);
    connect(&Navigator::instance(), &Navigator::requested, this, [this](ModuleId id, const QString &item) {
        openModule(id);
        if (!item.isEmpty())
            showModule(id)->openItem(item);
    });
    connect(&I18n::instance(), &I18n::languageChanged, this, &MainWindow::retranslate);
    connect(&ThemeNotifier::instance(), &ThemeNotifier::changed, this, &MainWindow::themeChanged);
    connect(&Navigator::instance(), &Navigator::weblinkRequested, this, &MainWindow::openWeblink);
    connect(&Account::instance(), &Account::changed, this, &MainWindow::updateAccount);
    connect(&Account::instance(), &Account::loggedIn, this, &MainWindow::synchronize);
    showModule(ModuleId::Home);
    updateAccount();
}

void MainWindow::synchronize(bool otherUser)
{
    // the automatic login may finish at any time, open dialogs and running actions need their editor
    const bool busy = !m_loginOpen
        && (QApplication::activeModalWidget() || QApplication::activePopupWidget()
            || QApplication::mouseButtons() != Qt::NoButton || Api::instance().isWaiting());
    if (busy) {
        QTimer::singleShot(SynchronizeRetry, this, [this, otherUser] { synchronize(otherUser); });
        return;
    }
    exchangeItems([otherUser] {
        const Sync::IdMap kept = otherUser ? Sync::instance().detach() : Sync::IdMap();
        Sync::IdMap ids = Sync::instance().synchronize();
        for (auto it = kept.cbegin(); it != kept.cend(); ++it)
            ids.insert(it.key(), ids.value(it.value(), it.value()));
        return ids;
    });
}

void MainWindow::exchangeItems(const std::function<QHash<QString, QString>()> &action)
{
    for (Module *module : std::as_const(m_modules)) {
        module->saveAll();
        module->closeItems();
    }
    QHash<QString, QString> ids;
    QString problem;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    try {
        ids = action();
    } catch (const Error &error) {
        problem = error.text;
    }
    for (Module *module : std::as_const(m_modules))
        module->reopenItems(ids);
    QApplication::restoreOverrideCursor();
    if (!problem.isEmpty())
        showError(this, problem);
}

void MainWindow::accountClicked()
{
    if (!Account::instance().isLoggedIn()) {
        m_loginOpen = true;
        showLogin(this);
        m_loginOpen = false;
        return;
    }
    showAccount(this, [this] {
        exchangeItems([] {
            Sync::instance().flush(LogoutTimeout);
            return Sync::instance().detach();
        });
        Account::instance().logout();
    });
}

void MainWindow::updateAccount()
{
    const Account &account = Account::instance();
    m_accountButton->setText(account.user().name);
    m_accountButton->setToolButtonStyle(account.isLoggedIn() ? Qt::ToolButtonTextBesideIcon : Qt::ToolButtonIconOnly);
    m_accountButton->setToolTip(account.isLoggedIn() ? T("USERACCOUNT") : T("LOGIN"));
}

void MainWindow::resetPassword(const QString &link)
{
    m_loginOpen = true;
    showResetPassword(this, link);
    m_loginOpen = false;
}

void MainWindow::openWeblink(const QString &address)
{
    const std::optional<Weblink> link = parseWeblink(address);
    if (!link) {
        showError(this, T("ERRORS.WEBLINKNOTFOUND"));
        return;
    }
    try {
        const Item item = loadShared(link->storageKey, link->guid);
        const ModuleId id =
            link->storageKey == ItemStore::automata().key() ? ModuleId::Automata : ModuleId::Grammars;
        showModule(id)->openShared(item);
    } catch (const Error &error) {
        showError(this, error.text);
    }
}

QWidget *MainWindow::createHeader()
{
    auto *header = new QWidget;
    header->setObjectName(QStringLiteral("header"));
    header->setFixedHeight(64);
    setThemedStyle(header, QStringLiteral("#header { background: @Header; }"
                                         "#header QLabel, #header QToolButton { color: white; font-size: 18px; }"));
    auto *row = new QHBoxLayout(header);
    row->setContentsMargins(12, 0, 16, 0);
    row->setSpacing(12);
    m_menuButton = iconButton(fa::Th, QString());
    m_menuButton->setIcon(icon(fa::Th, Qt::white));
    m_menuButton->setPopupMode(QToolButton::InstantPopup);
    m_menuButton->setMenu(new QMenu(m_menuButton));
    row->addWidget(m_menuButton);
    m_title = new QLabel;
    row->addWidget(m_title, 1);
    m_bookButton = iconButton(Book, T("BOOKTAB"));
    m_bookButton->setObjectName(QStringLiteral("book"));
    m_bookButton->setIcon(icon(Book, Qt::white));
    connect(m_bookButton, &QToolButton::clicked, this, &MainWindow::showBook);
    row->addWidget(m_bookButton);
    m_aboutButton = iconButton(InfoCircle, T("IMPRESS"));
    m_aboutButton->setObjectName(QStringLiteral("about"));
    m_aboutButton->setIcon(icon(InfoCircle, Qt::white));
    connect(m_aboutButton, &QToolButton::clicked, this, &MainWindow::showAbout);
    row->addWidget(m_aboutButton);
    m_themeButton = new QToolButton;
    m_themeButton->setObjectName(QStringLiteral("theme"));
    m_themeButton->setIconSize({20, 20});
    m_themeButton->setCursor(Qt::PointingHandCursor);
    connect(m_themeButton, &QToolButton::clicked, this,
            [] { setThemeMode(isDarkTheme() ? ThemeMode::Light : ThemeMode::Dark); });
    updateThemeButton();
    row->addWidget(m_themeButton);
    m_accountButton = iconButton(fa::User, QString());
    m_accountButton->setObjectName(QStringLiteral("account"));
    m_accountButton->setIcon(icon(fa::User, Qt::white));
    connect(m_accountButton, &QToolButton::clicked, this, &MainWindow::accountClicked);
    row->addWidget(m_accountButton);
    m_languageButton = new QToolButton;
    m_languageButton->setPopupMode(QToolButton::InstantPopup);
    m_languageButton->setMenu(new QMenu(m_languageButton));
    fillLanguageMenu();
    row->addWidget(m_languageButton);
    return header;
}

void MainWindow::fillLanguageMenu()
{
    QMenu *menu = m_languageButton->menu();
    menu->clear();
    for (const QString &language : I18n::instance().languages())
        menu->addAction(language, this, [language] { I18n::instance().setLanguage(language); });
    menu->addSeparator();
    menu->addAction(T("TRANSLATE"), this, [this] { showTranslations(this); });
}

void MainWindow::openModule(ModuleId id)
{
    if (id == ModuleId::Compilers)
        QDesktopServices::openUrl(QUrl(CompilersWebsite));
    else
        showModule(id);
}

Module *MainWindow::showModule(ModuleId id)
{
    Module *&module = m_modules[id];
    if (!module) {
        module = createModule(id, m_stack);
        m_stack->addWidget(module);
    }
    if (Module *previous = m_modules.value(m_current); previous && previous != module)
        previous->saveAll();
    m_current = id;
    m_stack->setCurrentWidget(module);
    module->activate();
    m_menuButton->setVisible(id != ModuleId::Home);
    m_title->setText(id == ModuleId::Home
                         ? QStringLiteral("FLA - <b>F</b>ormal <b>L</b>anguages and <b>A</b>utomata")
                         : moduleTitle(id));
    m_languageButton->setText(I18n::instance().language());
    QMenu *menu = m_menuButton->menu();
    menu->clear();
    menu->setStyleSheet(QStringLiteral("QMenu { icon-size: 36px; }"));
    for (ModuleId other : AllModules)
        menu->addAction(moduleIcon(other), moduleTitle(other), this, [this, other] { openModule(other); });
    return module;
}

void MainWindow::retranslate()
{
    for (Module *module : std::as_const(m_modules))
        module->retranslate();
    m_aboutButton->setToolTip(T("IMPRESS"));
    m_bookButton->setToolTip(T("BOOKTAB"));
    updateThemeButton();
    // not while the menu is still calling the action that has changed the language
    QTimer::singleShot(0, this, &MainWindow::fillLanguageMenu);
    updateAccount();
    showModule(m_current);
}

void MainWindow::updateThemeButton()
{
    m_themeButton->setIcon(isDarkTheme() ? sunIcon() : moonIcon());
    m_themeButton->setToolTip(isDarkTheme() ? T("LIGHTMODE") : T("DARKMODE"));
}

void MainWindow::themeChanged()
{
    updateThemeButton();
    for (Module *module : std::as_const(m_modules))
        module->retranslate(); // creates coloured texts and previews again
}

void MainWindow::showBook()
{
    const auto section = [](const char *title, const QStringList &texts) {
        return QStringLiteral("<h4>%1</h4><p>%2</p>").arg(T(title), texts.join(QLatin1String("</p><p>")));
    };
    showMessage(this, T("BOOKTAB"),
                QStringLiteral("<h3>%1</h3><p><b>%2</b><br>%3</p>").arg(T("BOOK.TITLE"), T("BOOK.SUBTITLE"), T("BOOK.AUTHORS"))
                    + section("BOOK.CONTENT", {T("BOOK.CONTENTTEXT1"), T("BOOK.CONTENTTEXT2")})
                    + section("BOOK.TOPICS", {T("BOOK.TOPICSTEXT")}) + section("BOOK.TARGET", {T("BOOK.TARGETTEXT")}));
}

void MainWindow::showAbout()
{
    const auto paragraph = [](const QString &text) { return QStringLiteral("<p>%1</p>").arg(text); };
    const QString text = paragraph(T("ABOUT.FLACITEXT")) + paragraph(T("ABOUT.FLACIREF"))
        + paragraph(T("ABOUT.FLACIBASE")) + paragraph(T("ABOUT.FLACIAUTHORS"))
        + paragraph(QStringLiteral("%1:<br>%2").arg(T("ABOUT.FLACISTUDENTS"), T("ABOUT.FLACISTUDENTLIST")))
        + paragraph(T("ABOUT.PORT"))
        + paragraph(QStringLiteral("%1:<br>"
                                   "<a href='https://www.qt.io'>Qt</a> (LGPL), "
                                   "<a href='https://github.com/zaach/jison'>Jison</a> (MIT), "
                                   "<a href='https://github.com/lagodiuk/earley-parser-js'>earley-parser-js</a> (Apache 2.0), "
                                   "<a href='https://fontawesome.com'>Font Awesome 4.6</a> (SIL OFL 1.1)")
                        .arg(T("ABOUT.FLACILIBS")));
    showMessage(this, T("ABOUT.FLACI"), text);
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    for (Module *module : std::as_const(m_modules))
        module->saveAll();
    if (Account::instance().isLoggedIn())
        Sync::instance().flush(QuitTimeout); // the rest is sent after the next start
    event->accept();
}

} // namespace flaci::gui
