#include "automatoneditor.h"
#include "canvas.h"
#include "core/ea.h"
#include "core/grammar.h"
#include "core/i18n.h"
#include "core/js.h"
#include "deltatable.h"
#include "gui/dialogs.h"
#include "gui/theme.h"
#include "popups.h"
#include "sidepanel.h"
#include "simulationpanel.h"
#include "simulationplayer.h"
#include "simulationviews.h"
#include "uitools.h"

#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDialog>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QPushButton>
#include <QShortcut>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidgetAction>
#include <ranges>

namespace flaci::automata {

using namespace flaci::gui;

namespace {

constexpr int SideWidth = 320;
constexpr int ToolBarHeight = 48;
constexpr int WideWindow = 1280; ///< tools show their text from here on
constexpr int SaveDelay = 3000;
constexpr int HintDuration = 3000;
constexpr double ExportScale = 2;

constexpr char16_t InfoCircle = 0xf05a, PlusCircle = 0xf055, LongArrow = 0xf178, CheckCircle = 0xf058,
                   Industry = 0xf275, ExternalLink = 0xf08e, QuestionCircle = 0xf059;

/// Arrow pointing to the upper right.
QIcon transitionIcon(const ThemeColor &colour)
{
    constexpr int Size = 64;
    QPixmap pixmap(Size, Size);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.translate(Size / 2.0, Size / 2.0);
    painter.rotate(-45);
    painter.setFont(iconFont(Size));
    painter.setPen(colour());
    painter.drawText(QRect(-Size, -Size, 2 * Size, 2 * Size), Qt::AlignCenter, QString(QChar(LongArrow)));
    return QIcon(pixmap);
}

/// Asks for one of the stored DEAs.
std::optional<Automaton> selectOtherAutomaton(QWidget *parent, const QString &ownId, const QStringList &alphabet)
{
    QDialog dialog(parent);
    dialog.setWindowTitle(T("AUTOEDIT.SELECTAUTOMATON"));
    dialog.setMinimumWidth(360);
    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(24, 20, 24, 16);
    layout->setSpacing(12);
    layout->addWidget(new QLabel(T("AUTOEDIT.AUTOMATON")));
    auto *box = new QComboBox;
    layout->addWidget(box);
    auto *sameAlphabet = new QCheckBox(T("AUTOEDIT.SAMEALPHABET"));
    sameAlphabet->setChecked(true);
    layout->addWidget(sameAlphabet);
    QPushButton *select = textButton(T("AUTOEDIT.SELECTAUTOMATON"), true);
    layout->addWidget(select);

    const auto sorted = [](QStringList list) {
        list.sort();
        return list;
    };
    const QList<Item> items = ItemStore::automata().items();
    const auto refresh = [&] {
        box->clear();
        for (const Item &item : items) {
            if (item.id == ownId || item.text("Type") != QLatin1String("DEA"))
                continue;
            if (!sameAlphabet->isChecked()
                || sorted(Automaton::fromJsonString(item.json).alphabet) == sorted(alphabet))
                box->addItem(item.name, item.json);
        }
        select->setEnabled(box->count() > 0);
    };
    refresh();
    QObject::connect(sameAlphabet, &QCheckBox::toggled, &dialog, refresh);
    QObject::connect(select, &QPushButton::clicked, &dialog, &QDialog::accept);
    if (dialog.exec() != QDialog::Accepted || box->currentIndex() < 0)
        return std::nullopt;
    return Automaton::fromJsonString(box->currentData().toString());
}

} // namespace

AutomatonEditor::AutomatonEditor(const Item &item, const ItemStore &store, QWidget *parent)
    : DocumentEditor(item, store, parent), m_document(item.json, typeFromName(item.text("Type"))),
      m_player(new SimulationPlayer(&m_document, this)), m_saveTimer(new QTimer(this)),
      m_language(I18n::instance().language())
{
    // a new automaton gets its first state here
    m_unsaved = !QJsonDocument::fromJson(item.json.toUtf8()).object().contains(QStringLiteral("States"));
    setFocusPolicy(Qt::StrongFocus);
    m_saveTimer->setSingleShot(true);
    m_saveTimer->setInterval(SaveDelay);
    connect(m_saveTimer, &QTimer::timeout, this, &AutomatonEditor::save);
    connect(&m_document, &AutomatonDocument::changed, this, &AutomatonEditor::documentChanged);
    connect(m_player, &SimulationPlayer::updated, this, &AutomatonEditor::updatePlaying);
    connect(m_player, &SimulationPlayer::limitReached, this, &AutomatonEditor::showMessage, Qt::QueuedConnection);
    if (m_unsaved)
        m_sidePage = AlphabetPage;
    build();
}

void AutomatonEditor::save()
{
    if (m_statePopup)
        m_statePopup->applyPending();
    m_alphabets->applyPending();
    m_saveTimer->stop();
    if (!m_unsaved)
        return;
    m_unsaved = false;
    m_item.json = m_document.toJson();
    m_item.setText("Type", typeName(m_document.type()));
    store();
}

void AutomatonEditor::activated()
{
    m_definition->setDescription(item().description);
    layoutOverlays();
}

void AutomatonEditor::retranslate()
{
    const QString language = I18n::instance().language();
    if (m_language == language)
        return;
    m_language = language;
    build();
}

// --- user interface ---------------------------------------------------------------------------------

void AutomatonEditor::build()
{
    delete m_statePopup;
    delete m_transitionPopup;
    if (m_root) {
        m_wideTools.clear();
        m_sideButtons.clear();
        delete m_root;
        delete layout();
    }
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    m_root = new QWidget;
    outer->addWidget(m_root);
    auto *rows = new QVBoxLayout(m_root);
    rows->setContentsMargins(0, 0, 0, 0);
    rows->setSpacing(0);
    rows->addWidget(createToolBar());
    rows->addWidget(createWorkArea(), 1);

    m_hint = new QLabel(m_root);
    setThemedStyle(m_hint, QStringLiteral("background: @Accent; color: #16302A; font-weight: bold; padding: 12px 20px; border-radius: 10px;"));
    m_hint->hide();
    m_hintTimer = new QTimer(m_hint);
    m_hintTimer->setSingleShot(true);
    m_hintTimer->setInterval(HintDuration);
    connect(m_hintTimer, &QTimer::timeout, m_hint, &QWidget::hide);

    m_definition->setDescription(item().description);
    showSidePage(m_sidePage);
    setSimulationVisible(m_simulationVisible);
    updateToolBar();
    updatePlaying();
}

QToolButton *AutomatonEditor::addTool(QWidget *bar, const QIcon &icon, const QString &toolTip, const QString &text)
{
    auto *button = new QToolButton;
    button->setIcon(icon);
    button->setIconSize({20, 20});
    button->setToolTip(toolTip);
    button->setCursor(Qt::PointingHandCursor);
    button->setFocusPolicy(Qt::NoFocus);
    button->setMinimumWidth(38);
    button->setFixedHeight(36);
    button->setToolButtonStyle(text.isEmpty() ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon);
    button->setText(text);
    bar->layout()->addWidget(button);
    return button;
}

QWidget *AutomatonEditor::createToolBar()
{
    auto *bar = new QWidget;
    bar->setObjectName(QStringLiteral("toolBar"));
    bar->setFixedHeight(ToolBarHeight);
    setThemedStyle(bar, QStringLiteral("#toolBar { background: @ToolBar; border-bottom: 1px solid @Border; }"
                                      "QToolButton { color: @ToolBarText; padding: 4px 9px; font-weight: bold; }"
                                      "QToolButton:hover { background: @Hover; }"
                                      "QToolButton:checked { background: @ToolActiveFill; color: @ToolActive; }"
                                      "QToolButton:disabled { color: @Disabled; }"));
    auto *row = new QHBoxLayout(bar);
    row->setContentsMargins(8, 0, 8, 0);
    row->setSpacing(4);
    const auto plain = [](char16_t glyph) { return icon(glyph, color::ToolBarText); };
    const AutomatonType type = m_document.type();

    const QString alphabet = isPushdown(type) ? T("ALPHABETS") : T("ALPHABET");
    m_sideButtons = {addTool(bar, plain(InfoCircle), {}, T("AUTOEDIT.DEFINITION")),
                     addTool(bar, {}, {}, QStringLiteral("Σ  ") + alphabet)};
    for (const auto [page, button] : std::views::enumerate(std::as_const(m_sideButtons))) {
        button->setCheckable(true);
        connect(button, &QToolButton::clicked, this, [this, page] {
            closePopups();
            showSidePage(m_sidePage == page ? int(NoPage) : page);
        });
    }
    m_sideButtons[AlphabetPage]->setToolButtonStyle(Qt::ToolButtonTextOnly);
    row->addSpacing(8);

    QToolButton *addState = addTool(bar, plain(PlusCircle), T("AUTOEDIT.CREATENEWSTATE"));
    addState->setObjectName(QStringLiteral("addState"));
    connect(addState, &QToolButton::clicked, this, [this] {
        closePopups();
        m_document.addState();
    });
    m_transitionButton = addTool(bar, transitionIcon(color::ToolBarText), T("AUTOEDIT.CREATENEWTRANSITION"));
    m_transitionButton->setObjectName(QStringLiteral("addTransition"));
    connect(m_transitionButton, &QToolButton::clicked, this, [this] {
        closePopups();
        m_view->canvas()->setTransitionMode(!m_view->canvas()->transitionMode());
    });
    if (isFinite(type))
        connect(addTool(bar, plain(fa::Table), T("AUTOEDIT.DELTATABLE")), &QToolButton::clicked, this,
                &AutomatonEditor::editDeltaTable);
    m_undoButton = addTool(bar, plain(fa::Undo), T("UNDO"));
    m_undoButton->setObjectName(QStringLiteral("undo"));
    connect(m_undoButton, &QToolButton::clicked, this, [this] {
        closePopups();
        m_document.undo();
    });
    m_redoButton = addTool(bar, plain(fa::Repeat), T("REDO"));
    m_redoButton->setObjectName(QStringLiteral("redo"));
    // shortcuts of buttons are delayed by an animation and lose fast repetitions
    connect(new QShortcut(QKeySequence::Undo, bar), &QShortcut::activated, m_undoButton, &QToolButton::click);
    connect(new QShortcut(QKeySequence::Redo, bar), &QShortcut::activated, m_redoButton, &QToolButton::click);
    connect(m_redoButton, &QToolButton::clicked, this, [this] {
        closePopups();
        m_document.redo();
    });

    const auto addWide = [&](char16_t glyph, const QString &text) {
        QToolButton *button = addTool(bar, plain(glyph), text);
        m_wideTools.append({button, text});
        return button;
    };
    connect(addWide(fa::Magic, T("AUTOEDIT.AUTOLAYOUTGRAPH")), &QToolButton::clicked, this,
            &AutomatonEditor::autoLayoutAll);
    connect(addWide(CheckCircle, T("AUTOEDIT.CHECKAUTOMATON")), &QToolButton::clicked, this,
            &AutomatonEditor::checkVerbose);
    m_simulationButton = addWide(fa::Play, T("AUTOEDIT.SIMULATION"));
    m_simulationButton->setObjectName(QStringLiteral("simulation"));
    m_simulationButton->setCheckable(true);
    connect(m_simulationButton, &QToolButton::clicked, this, [this] {
        closePopups();
        setSimulationVisible(!m_simulationVisible);
    });
    QToolButton *transform = addWide(Industry, T("AUTOEDIT.TRANSFORMATIONS"));
    QToolButton *convert = addWide(ExternalLink, T("AUTOEDIT.CONVERTS"));
    for (QToolButton *button : {transform, convert}) {
        button->setPopupMode(QToolButton::InstantPopup);
        auto *menu = new QMenu(button);
        connect(menu, &QMenu::aboutToShow, this, &AutomatonEditor::closePopups);
        button->setMenu(menu);
    }
    fillMenus(transform->menu(), convert->menu());
    transform->setEnabled(!transform->menu()->isEmpty());
    row->addStretch();
    return bar;
}

void AutomatonEditor::addMenuEntry(QMenu *menu, const char *textKey, void (AutomatonEditor::*action)(), bool hasHint)
{
    const QString key = QStringLiteral("AUTOEDIT.TRANSFORM.") + QLatin1String(textKey);
    auto *entry = new QWidget;
    auto *row = new QHBoxLayout(entry);
    row->setContentsMargins(4, 0, 4, 0);
    row->setSpacing(0);
    QPushButton *button = textButton(buttonText(T(key)));
    button->setStyleSheet(QStringLiteral("text-align: left; padding: 10px 12px;"));
    connect(button, &QPushButton::clicked, this, [this, menu, action] {
        menu->close();
        guarded([this, action] { (this->*action)(); });
    }, Qt::QueuedConnection);
    row->addWidget(button, 1);
    if (hasHint) {
        QToolButton *hint = iconButton(QuestionCircle, T(key + QStringLiteral("HINT")));
        hint->setIcon(icon(QuestionCircle, color::Primary));
        connect(hint, &QToolButton::clicked, this, [this, menu, key] {
            menu->close();
            gui::showMessage(this, T("DESCRIPTION"), T(key + QStringLiteral("HINT")));
        }, Qt::QueuedConnection);
        row->addWidget(hint);
    }
    auto *widgetAction = new QWidgetAction(menu);
    widgetAction->setDefaultWidget(entry);
    menu->addAction(widgetAction);
}

void AutomatonEditor::fillMenus(QMenu *transformations, QMenu *conversions)
{
    using Editor = AutomatonEditor;
    const AutomatonType type = m_document.type();
    if (type == AutomatonType::NEA) {
        addMenuEntry(transformations, "NEAWITHOUTEPSILON", &Editor::removeEpsilon);
        addMenuEntry(transformations, "OPTIMIZENEA", &Editor::optimise);
        addMenuEntry(conversions, "NEATODEA", &Editor::convertToDEA);
    }
    if (type == AutomatonType::DEA) {
        addMenuEntry(transformations, "MINIMALDEA", &Editor::minimise);
        addMenuEntry(transformations, "COMBINETWOEA", &Editor::combine);
        addMenuEntry(conversions, "DEATONEA", &Editor::convertToNEA);
    }
    if (type == AutomatonType::NKA)
        addMenuEntry(transformations, "7TO6TUPLENKA", &Editor::toSixTuple);
    if (isFinite(type) || isPushdown(type))
        addMenuEntry(conversions, "TOGRAMMAR", &Editor::convertToGrammar);
    if (isFinite(type))
        addMenuEntry(conversions, "EATOREGEXP", &Editor::showRegex);
    addMenuEntry(conversions, "DOWNLOADGRAPHSVG", &Editor::downloadSvg, false);
    addMenuEntry(conversions, "DOWNLOADGRAPHPNG", &Editor::downloadPng, false);
    if (type != AutomatonType::MEALY && type != AutomatonType::MOORE)
        addMenuEntry(conversions, "TRANSFORMTOLATEX", &Editor::showLatex, false);
}

QWidget *AutomatonEditor::createWorkArea()
{
    auto *area = new QWidget;
    auto *columns = new QHBoxLayout(area);
    columns->setContentsMargins(0, 0, 0, 0);
    columns->setSpacing(0);

    m_side = new QWidget;
    m_side->setObjectName(QStringLiteral("side"));
    setThemedStyle(m_side, QStringLiteral("#side { background: @Surface; border-right: 1px solid @BorderStrong; }"));
    m_side->setFixedWidth(SideWidth);
    auto *side = new QVBoxLayout(m_side);
    side->setContentsMargins(0, 0, 1, 0);
    m_definition = new DefinitionPanel(&m_document);
    m_alphabets = new AlphabetPanel(&m_document);
    side->addWidget(m_definition);
    side->addWidget(m_alphabets);
    connect(m_definition, &DefinitionPanel::allowPartialChanged, this, &AutomatonEditor::partialityChanged,
            Qt::QueuedConnection);
    columns->addWidget(m_side);

    auto *right = new QVBoxLayout;
    right->setSpacing(0);
    auto *upper = new QWidget;
    auto *upperRow = new QHBoxLayout(upper);
    upperRow->setContentsMargins(0, 0, 0, 0);
    upperRow->setSpacing(0);
    m_view = new CanvasView(&m_document);
    m_view->canvas()->setZoom(m_zoom);
    m_view->installEventFilter(this);
    upperRow->addWidget(m_view, 1);
    m_simulationPanel = new SimulationPanel(&m_document, m_player);
    m_simulationPanel->setFixedWidth(SideWidth);
    upperRow->addWidget(m_simulationPanel);
    right->addWidget(upper, 7);

    m_tracePanel = new QWidget;
    m_tracePanel->setObjectName(QStringLiteral("trace"));
    setThemedStyle(m_tracePanel, QStringLiteral("#trace { background: @Surface; border-top: 1px solid @BorderStrong; }"));
    auto *trace = new QVBoxLayout(m_tracePanel);
    trace->setContentsMargins(8, 6, 0, 0);
    trace->setSpacing(6);
    m_traceTitle = new QLabel;
    trace->addWidget(m_traceTitle);
    trace->addWidget(new TraceView(&m_document, m_player), 1);
    right->addWidget(m_tracePanel, 3);
    columns->addLayout(right, 1);

    m_zoomBar = new ZoomBar(m_view);
    m_zoomBar->setZoom(m_zoom);
    connect(m_zoomBar, &ZoomBar::selected, this, [this](int percent) {
        m_zoom = percent;
        m_zoomBar->setZoom(percent);
        m_view->canvas()->setZoom(percent);
        closePopups();
    });
    m_tape = m_document.type() == AutomatonType::TM ? new TapeView(m_player, m_view) : nullptr;
    const bool hasStack = !m_tape && !isFinite(m_document.type());
    m_stack = hasStack ? new StackView(&m_document, m_player, m_view) : nullptr;

    Canvas *canvas = m_view->canvas();
    connect(canvas, &Canvas::stateClicked, this, &AutomatonEditor::openStatePopup);
    connect(canvas, &Canvas::transitionClicked, this, &AutomatonEditor::openTransitionPopup);
    connect(canvas, &Canvas::backgroundPressed, this, &AutomatonEditor::closePopups);
    connect(canvas, &Canvas::hint, this, &AutomatonEditor::showHint);
    connect(canvas, &Canvas::transitionModeChanged, this,
            [this](bool on) { m_transitionButton->setIcon(transitionIcon(on ? color::ToolActive : color::ToolBarText)); });
    connect(m_simulationPanel, &SimulationPanel::startRequested, this, &AutomatonEditor::startSimulation);
    connect(m_simulationPanel, &SimulationPanel::restartRequested, this,
            [this] { guarded([this] { m_player->restart(); }); });
    connect(m_simulationPanel, &SimulationPanel::randomRequested, this,
            [this] { guarded([this] { randomiseInput(); }); });
    connect(m_simulationPanel, &SimulationPanel::checkRequested, this,
            [this](const QList<QStringList> &inputs) { guarded([&] { checkInputs(inputs); }); },
            Qt::QueuedConnection);
    return area;
}

void AutomatonEditor::showSidePage(int page)
{
    m_sidePage = page;
    m_side->setVisible(page != NoPage);
    m_definition->setVisible(page == DefinitionPage);
    m_alphabets->setVisible(page == AlphabetPage);
    m_sideButtons[DefinitionPage]->setIcon(icon(InfoCircle, page == DefinitionPage ? color::ToolActive : color::ToolBarText));
    for (const auto [i, button] : std::views::enumerate(std::as_const(m_sideButtons)))
        button->setChecked(i == page);
}

void AutomatonEditor::setSimulationVisible(bool visible)
{
    m_simulationVisible = visible;
    m_simulationPanel->setVisible(visible);
    m_tracePanel->setVisible(visible);
    m_simulationButton->setChecked(visible);
    m_simulationButton->setIcon(icon(fa::Play, visible ? color::ToolActive : color::ToolBarText));
    if (!visible)
        m_player->clear();
    updatePlaying();
    layoutOverlays();
}

bool AutomatonEditor::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_view && event->type() == QEvent::Resize)
        layoutOverlays();
    return DocumentEditor::eventFilter(watched, event);
}

void AutomatonEditor::layoutOverlays()
{
    const QSize view = m_view->size();
    m_zoomBar->move(view.width() - m_zoomBar->width() - 16, view.height() - m_zoomBar->height() - 16);
    m_zoomBar->raise();
    if (m_tape) {
        m_tape->setGeometry(24, view.height() - 80, std::max(100, view.width() - 24 - 160), 64);
        m_tape->raise();
    }
    if (m_stack) {
        m_stack->move(24, 24);
        m_stack->setMaximumPanelHeight(view.height() - 48);
        m_stack->raise();
    }
}

void AutomatonEditor::resizeEvent(QResizeEvent *event)
{
    DocumentEditor::resizeEvent(event);
    for (const auto &[button, text] : std::as_const(m_wideTools)) {
        button->setText(width() >= WideWindow ? text : QString());
        button->setToolButtonStyle(width() >= WideWindow ? Qt::ToolButtonTextBesideIcon : Qt::ToolButtonIconOnly);
    }
}

void AutomatonEditor::updateToolBar()
{
    m_undoButton->setEnabled(m_document.canUndo());
    m_redoButton->setEnabled(m_document.canRedo());
}

void AutomatonEditor::updatePlaying()
{
    const Configuration *current = m_simulationVisible ? m_player->configuration() : nullptr;
    if (!current)
        m_view->canvas()->setPlaying(0, {}, -1);
    else if (m_player->showsTransition())
        m_view->canvas()->setPlaying(0, {current->state, current->transition}, current->label);
    else
        m_view->canvas()->setPlaying(current->state, {}, -1);
    for (QWidget *overlay : {static_cast<QWidget *>(m_tape), static_cast<QWidget *>(m_stack)})
        if (overlay)
            overlay->setVisible(current != nullptr);
    QString word = m_player->input().join(QLatin1Char(' ')).toHtmlEscaped();
    if (word.isEmpty())
        word = QStringLiteral("ε");
    m_traceTitle->setText(QStringLiteral("<b>%1 %2</b>").arg(T("AUTOEDIT.CONFIGLISTFOR"), current ? word : QString()));
}

void AutomatonEditor::documentChanged(AutomatonDocument::Change change)
{
    using Change = AutomatonDocument::Change;
    m_unsaved = true;
    m_saveTimer->start();
    updateToolBar();
    if (change == Change::Content || change == Change::Replaced)
        m_player->clear(); // the results refer to the previous automaton
    const Automaton &a = m_document.automaton();
    if (change == Change::Replaced || (m_statePopup && !a.stateById(m_statePopup->state()))
        || (m_transitionPopup
            && (!findTransition(a, m_transitionPopup->transition())
                || findTransition(a, m_transitionPopup->transition())->target != m_transitionPopup->target())))
        closePopups();
}

void AutomatonEditor::openStatePopup(int state, const QPoint &globalPosition)
{
    const bool wasOpen = m_statePopup && m_statePopup->state() == state;
    closePopups();
    if (wasOpen)
        return; // the second click closes it
    m_view->canvas()->select(state);
    m_statePopup = new StatePopup(&m_document, state, this);
    m_statePopup->openAt(mapFromGlobal(globalPosition));
}

void AutomatonEditor::openTransitionPopup(const TransitionRef &transition, const QPoint &globalPosition)
{
    closePopups();
    m_view->canvas()->select(0, transition);
    m_transitionPopup = new TransitionPopup(&m_document, transition, this);
    m_transitionPopup->openAt(mapFromGlobal(globalPosition));
}

void AutomatonEditor::closePopups()
{
    if (StatePopup *popup = m_statePopup) {
        m_statePopup.clear(); // applying the texts changes the document again
        popup->applyPending();
        popup->hide();
        popup->deleteLater();
    }
    if (TransitionPopup *popup = m_transitionPopup) {
        m_transitionPopup.clear();
        popup->hide();
        popup->deleteLater();
    }
    m_view->canvas()->clearSelection();
    m_simulationPanel->closeKeyboard();
}

void AutomatonEditor::showHint(const QString &text)
{
    m_hint->setText(text);
    m_hint->adjustSize();
    m_hint->move(m_view->mapTo(m_root, QPoint(16, m_view->height() - m_hint->height() - 16)));
    m_hint->show();
    m_hint->raise();
    m_hintTimer->start();
}

void AutomatonEditor::showMessage(const QString &text) { gui::showMessage(this, T("HINT"), text); }

void AutomatonEditor::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        m_view->canvas()->setTransitionMode(false);
        closePopups();
        return;
    }
    if (!m_simulationPanel->isKeyboardOpen()) {
        DocumentEditor::keyPressEvent(event);
        return;
    }
    // the text is matched symbol by symbol, as a word entered in the input field
    QString text;
    if (event->matches(QKeySequence::Paste))
        text = QGuiApplication::clipboard()->text();
    else if (!(event->modifiers() & (Qt::ControlModifier | Qt::AltModifier)) || !event->text().isEmpty())
        text = event->text();
    m_player->stop();
    for (QChar c : std::as_const(text))
        m_document.appendInput(QString(c));
}

// --- actions ----------------------------------------------------------------------------------------

void AutomatonEditor::guarded(const std::function<void()> &action)
{
    try {
        action();
    } catch (const Error &error) {
        showError(this, error.text);
    }
}

bool AutomatonEditor::ensureCorrect()
{
    if (m_document.check().correct)
        return true;
    showMessage(T("ERRORS.AUTOMATONERRORS"));
    return false;
}

void AutomatonEditor::checkVerbose()
{
    closePopups();
    const CheckResult check = m_document.check();
    if (check.incomplete)
        askComplete();
    else
        showMessage(check.message.text());
}

void AutomatonEditor::askComplete()
{
    if (confirm(this, T("HINT"), T("AUTOEDIT.CHECKASKTOCOMPLETE")))
        guarded([this] { complete(); });
}

void AutomatonEditor::complete()
{
    const bool mealy = m_document.type() == AutomatonType::MEALY;
    const QList<State> &states = m_document.automaton().states;
    const bool hasFinal = std::any_of(states.cbegin(), states.cend(), [](const State &s) { return s.final; });
    if (m_document.type() == AutomatonType::DEA && !hasFinal) {
        showMessage(T("ERRORS.NEEDFINALSTATE"));
        return;
    }
    replaceBy([mealy](const Automaton &a) { return mealy ? completeMealy(a) : completeDEA(a); });
}

void AutomatonEditor::partialityChanged()
{
    const Automaton &a = m_document.automaton();
    if (a.allowPartial && m_document.type() == AutomatonType::DEA) {
        const Automaton reduced = removeTrapStates(a);
        if (reduced.states.size() != a.states.size() && reduced.startState()
            && confirm(this, T("HINT"), T("AUTOEDIT.ASKREMOVETRAPSTATES")))
            m_document.replace(reduced);
    } else if (!m_document.check().correct) {
        askComplete();
    }
}

/// Replaces the content by a transformed automaton; the calculation does not block the window.
void AutomatonEditor::replaceBy(const std::function<Automaton(const Automaton &)> &transformation)
{
    closePopups();
    const Automaton source = m_document.automaton();
    Automaton result;
    runInBackground(this, [&] { result = transformation(source); });
    result.allowPartial = source.allowPartial;
    m_document.replace(result);
}

void AutomatonEditor::openAsNew(const Automaton &automaton, AutomatonType type)
{
    Item created;
    created.name = item().name;
    created.json = automaton.toJsonString();
    created.setText("Type", typeName(type));
    created = ItemStore::automata().add(created);
    Navigator::instance().open(ModuleId::Automata, created.id);
}

void AutomatonEditor::autoLayoutAll()
{
    guarded([this] { replaceBy([](const Automaton &a) { return autoLayout(a); }); });
}

void AutomatonEditor::editDeltaTable()
{
    closePopups();
    DeltaTable table(&m_document, this);
    table.exec();
    const QList<int> added = table.newStates();
    if (added.isEmpty())
        return;
    guarded([&] {
        replaceBy([&added](Automaton a) {
            for (int id : added)
                a = autoLayout(a, {.onlyState = id});
            return a;
        });
    });
}

void AutomatonEditor::minimise()
{
    if (!ensureCorrect())
        return;
    replaceBy([](const Automaton &a) { return autoLayout(minimalDEA(a.allowPartial ? completeDEA(a) : a)); });
}

void AutomatonEditor::removeEpsilon()
{
    if (ensureCorrect())
        replaceBy([](const Automaton &a) { return autoLayout(removeEpsilonNEA(a), {.transitionsOnly = true}); });
}

void AutomatonEditor::optimise()
{
    if (ensureCorrect())
        replaceBy([](const Automaton &a) { return cleanupNEA(a); });
}

void AutomatonEditor::combine()
{
    if (!ensureCorrect())
        return;
    if (const auto other = selectOtherAutomaton(this, item().id, m_document.automaton().alphabet))
        combineWith(*other);
}

void AutomatonEditor::combineWith(const Automaton &other)
{
    replaceBy([&other](const Automaton &a) { return autoLayout(combineEA(a, other)); });
}

void AutomatonEditor::toSixTuple()
{
    if (ensureCorrect())
        replaceBy([](const Automaton &a) { return build6from7tupleKA(a); });
}

void AutomatonEditor::convertToDEA()
{
    if (!ensureCorrect())
        return;
    const Automaton source = m_document.automaton();
    Automaton result;
    runInBackground(this, [&] { result = autoLayout(neaToDea(source), {.rename = true}); });
    openAsNew(result, AutomatonType::DEA);
}

void AutomatonEditor::convertToNEA()
{
    if (!ensureCorrect())
        return;
    const Automaton result = removeTrapStates(m_document.automaton());
    // without a start state (empty language) nothing would be left to work with
    openAsNew(result.startState() ? result : m_document.automaton(), AutomatonType::NEA);
}

void AutomatonEditor::convertToGrammar()
{
    if (!ensureCorrect())
        return;
    const Automaton source = m_document.automaton();
    const bool pushdown = isPushdown(m_document.type());
    QString text;
    runInBackground(this, [&] {
        text = pushdown ? removeChainsGrammar(cleanupGrammar(kaToGrammar(source))) : eaToGrammar(source);
    });
    const Grammar grammar = parseBNF(text);
    const QJsonObject content{
        {QStringLiteral("bnf"), grammar.rulesToJson()},
        {QStringLiteral("lex"), QJsonObject{{QStringLiteral("rules"), grammar.lexToJson()}}},
        {QStringLiteral("inputText"), text},
        {QStringLiteral("testInput"), pushdown ? source.simulationInput.join(QString()) : QString()}};
    Item created;
    created.name = item().name;
    created.json = QString::fromUtf8(QJsonDocument(content).toJson(QJsonDocument::Compact));
    created.setText("Language", QStringLiteral("L"));
    created.setText("GrammarText", text);
    created = ItemStore::grammars().add(created);
    Navigator::instance().open(ModuleId::Grammars, created.id);
}

void AutomatonEditor::showRegex()
{
    if (!ensureCorrect())
        return;
    const bool completeFirst = m_document.type() == AutomatonType::DEA && m_document.automaton().allowPartial;
    const Automaton source = m_document.automaton();
    QString regex;
    runInBackground(this, [&] { regex = eaToRegex(completeFirst ? completeDEA(source) : source); });
    if (showCopyDialog(this, T("REGEXPEDIT.REGEXP"), T("AUTOEDIT.TRANSFORM.EATOREGEXPTEXT"), regex,
                       T("REGEXPEDIT.OPENIN")))
        Navigator::instance().open(ModuleId::RegExp, regex);
}

void AutomatonEditor::showLatex()
{
    if (ensureCorrect())
        showCopyDialog(this, T("AUTOEDIT.TRANSFORM.TRANSFORMTOLATEX"), T("AUTOEDIT.TRANSFORM.TRANSFORMTOLATEXTEXT"),
                       automatonToLatex(m_document.automaton(), m_document.type(), item().name));
}

void AutomatonEditor::downloadSvg()
{
    saveFile(this, fileNameFor(item().name + QStringLiteral(".svg")), QStringLiteral("SVG (*.svg)"),
             renderSvg(m_document.automaton(), m_document.type(), item().name));
}

void AutomatonEditor::downloadPng()
{
    saveImage(this, fileNameFor(item().name + QStringLiteral(".png")),
              renderImage(m_document.automaton(), m_document.type(), ExportScale));
}

void AutomatonEditor::startSimulation()
{
    closePopups();
    guarded([this] {
        if (!m_document.check().correct) {
            showMessage(T("AUTOEDIT.ERRORHINT"));
            checkVerbose();
            return;
        }
        setSimulationVisible(true);
        m_document.rememberInput();
        m_player->start();
    });
}

void AutomatonEditor::randomiseInput()
{
    if (!ensureCorrect())
        return;
    m_player->stop();
    const Automaton source = m_document.automaton();
    const AutomatonType type = m_document.type();
    QStringList word;
    if (type == AutomatonType::TM) // there is no grammar to derive accepted words from
        word = randomInput(source.alphabet, source.simulationInput);
    else
        runInBackground(this, [&] { word = randomAcceptedInput(source, type, source.simulationInput); });
    m_document.setInput(word);
}

void AutomatonEditor::checkInputs(const QList<QStringList> &inputs)
{
    if (!m_document.check().correct) {
        showMessage(T("AUTOEDIT.ERRORHINT"));
        checkVerbose();
        return;
    }
    Message limit;
    for (const QStringList &input : inputs) {
        const SimulationResult result = simulate(m_document.automaton(), m_document.type(), input);
        m_document.setAccepted(input, result.accepted());
        if (limit.isEmpty())
            limit = result.message;
    }
    if (!limit.isEmpty())
        showMessage(limit.text());
}

} // namespace flaci::automata
