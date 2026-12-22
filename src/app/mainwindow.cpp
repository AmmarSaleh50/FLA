#include "mainwindow.h"
#include "accountdialogs.h"
#include "core/account.h"
#include "core/api.h"
#include "core/i18n.h"
#include "core/sync.h"
#include "gui/dialogs.h"
#include "gui/sharing.h"
#include "gui/theme.h"
#include "homepage.h"
#include "moduleicons.h"
#include "tape.h"
#include "themepicker.h"
#include "translationdialog.h"

#include <QApplication>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QScrollArea>
#include <QStackedWidget>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidgetAction>

namespace flaci::gui {

namespace {

constexpr char16_t InfoCircle = 0xf05a;
constexpr char16_t Book = 0xf02d;
constexpr int HeaderHeight = 80;
constexpr int SynchronizeRetry = 500;
constexpr int LogoutTimeout = 15000;
constexpr int QuitTimeout = 5000;

Module *createModule(ModuleId id, QWidget *parent)
{
    switch (id) {
    case ModuleId::Home: return createHomePage(parent);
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
    header->setFixedHeight(HeaderHeight);
    setThemedStyle(header, QStringLiteral("#header { background: @Header; }"
                                         "#header QToolButton { color: @Chalk; font-weight: bold; padding: 8px; }"
                                         "#header QToolButton:hover, #header QToolButton:focus { background: rgba(243,241,228,0.16); }"));
    auto *row = new QHBoxLayout(header);
    row->setContentsMargins(0, 0, 16, 0);
    row->setSpacing(4);
    m_tape = new Tape;
    connect(m_tape, &Tape::selected, this, &MainWindow::openModule);
    row->addWidget(m_tape, 1);
    row->addSpacing(8);
    m_bookButton = iconButton(Book, T("BOOKTAB"));
    m_bookButton->setObjectName(QStringLiteral("book"));
    m_bookButton->setIcon(icon(Book, color::Chalk));
    connect(m_bookButton, &QToolButton::clicked, this, &MainWindow::showBook);
    row->addWidget(m_bookButton);
    m_aboutButton = iconButton(InfoCircle, T("IMPRESS"));
    m_aboutButton->setObjectName(QStringLiteral("about"));
    m_aboutButton->setIcon(icon(InfoCircle, color::Chalk));
    connect(m_aboutButton, &QToolButton::clicked, this, &MainWindow::showAbout);
    row->addWidget(m_aboutButton);
    m_themeButton = new QToolButton;
    m_themeButton->setObjectName(QStringLiteral("theme"));
    m_themeButton->setIconSize({20, 20});
    m_themeButton->setCursor(Qt::PointingHandCursor);
    connect(m_themeButton, &QToolButton::clicked, this,
            [] { setThemeMode(isDarkTheme() ? ThemeMode::Light : ThemeMode::Dark); });
    row->addWidget(m_themeButton);
    m_paletteButton = iconButton(fa::PaintBrush, QString());
    m_paletteButton->setObjectName(QStringLiteral("themes"));
    m_paletteButton->setIcon(icon(fa::PaintBrush, color::Chalk));
    m_paletteButton->setPopupMode(QToolButton::InstantPopup);
    auto *themes = new QMenu(m_paletteButton);
    m_themePicker = new ThemePicker(themes);
    auto *action = new QWidgetAction(themes);
    action->setDefaultWidget(m_themePicker);
    themes->addAction(action);
    m_paletteButton->setMenu(themes);
    row->insertWidget(row->indexOf(m_themeButton), m_paletteButton);
    m_accountButton = iconButton(fa::User, QString());
    m_accountButton->setObjectName(QStringLiteral("account"));
    m_accountButton->setIcon(icon(fa::User, color::Chalk));
    connect(m_accountButton, &QToolButton::clicked, this, &MainWindow::accountClicked);
    row->addWidget(m_accountButton);
    updateThemeButton();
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
    if (id != ModuleId::Compilers)
        showModule(id);
    else if (confirmOnce(this, T("MODULETDIAG"), QStringLiteral("%1<br><br><b>%2</b>").arg(T("OPENWEBSITE"), CompilersWebsite),
                         QStringLiteral("openWebsite")))
        QDesktopServices::openUrl(QUrl(CompilersWebsite));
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
    m_tape->setCurrent(id);
    m_languageButton->setText(I18n::instance().language());
    return module;
}

void MainWindow::retranslate()
{
    for (Module *module : std::as_const(m_modules))
        module->retranslate();
    m_aboutButton->setToolTip(T("IMPRESS"));
    m_bookButton->setToolTip(T("BOOKTAB"));
    m_tape->retranslate();
    updateThemeButton();
    // not while the menu is still calling the action that has changed the language
    QTimer::singleShot(0, this, &MainWindow::fillLanguageMenu);
    updateAccount();
    showModule(m_current);
}

void MainWindow::updateThemeButton()
{
    m_themeButton->setIcon(isDarkTheme() ? sunIcon() : moonIcon());
    m_paletteButton->setToolTip(T("THEME"));
    m_themePicker->retranslate();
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
                                   "<a href='https://fontawesome.com'>Font Awesome 4.6</a> (SIL OFL 1.1), "
                                   "<a href='https://www.recursive.design'>Recursive</a> (SIL OFL 1.1)")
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
