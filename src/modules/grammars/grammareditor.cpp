#include "grammareditor.h"
#include "core/ea.h"
#include "core/i18n.h"
#include "grammartext.h"
#include "gui/dialogs.h"
#include "gui/rulediagram.h"
#include "gui/theme.h"
#include "ll1dialog.h"
#include "treeview.h"

#include <QComboBox>
#include <QDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QResizeEvent>
#include <QShortcut>
#include <QSplitter>
#include <QStackedWidget>
#include <QTextBrowser>
#include <QTimer>
#include <QToolButton>
#include <QWidgetAction>

namespace flaci::gui {

using namespace grammars;

namespace {

constexpr int SaveDelay = 1000;
constexpr int WideToolBar = 1160; ///< from this width on the menus show their names

namespace glyph {
constexpr char16_t Font = 0xf031, ObjectGroup = 0xf247, Tags = 0xf02c, Eye = 0xf06e, CheckCircle = 0xf058,
    Industry = 0xf275, ExternalLink = 0xf08e, List = 0xf03a, CaretDown = 0xf0d7, Bug = 0xf188,
    QuestionCircle = 0xf059, ArrowUp = 0xf062;
}

QToolButton *barButton(char16_t glyph, const char *name)
{
    QToolButton *button = iconButton(glyph, QString());
    button->setIcon(icon(glyph, color::ToolBarText));
    button->setObjectName(QLatin1String(name));
    button->setMinimumHeight(36);
    return button;
}

QString symbolsHtml(const QList<Symbol> &symbols)
{
    static const ThemeColor TerminalBackground = color::SurfaceDim;
    if (symbols.isEmpty())
        return QStringLiteral("ε");
    QString html;
    for (const Symbol &symbol : symbols)
        html += QStringLiteral("<span style='%1'>%2</span> ")
                    .arg(symbol.nonterminal ? QStringLiteral("color:") + color::Error().name()
                                             : QStringLiteral("background:") + TerminalBackground().name(),
                         symbol.name.toHtmlEscaped());
    return html;
}

QString stepsHtml(const QList<DerivationStep> &steps)
{
    static const QString row = QStringLiteral(
        "<tr><td style='border-bottom:1px solid gray'>%1</td><td style='border-bottom:1px solid gray'>%2</td></tr>");
    QString html = QStringLiteral("<table width='100%' cellpadding='5' cellspacing='0' style='border-collapse:collapse'>")
        + row.arg(T("KFGEDIT.SATZFORM"), T("KFGEDIT.USEDRULE"));
    for (const DerivationStep &step : steps)
        html += row.arg(symbolsHtml(step.form),
                        step.rule.isEmpty() ? QString()
                                            : symbolsHtml({{step.rule, true}}) + QStringLiteral("→ ")
                                                + symbolsHtml(step.expansion));
    return html + QStringLiteral("</table>");
}

} // namespace

QString fullGrammarHtml(const Grammar &grammar)
{
    const auto coloured = [](const QString &colour, const QString &text) {
        return QStringLiteral("<span style='color:%1'>%2</span>").arg(colour, text.toHtmlEscaped());
    };
    const QString nonterminalColour = color::Nonterminal().name();
    const auto quoted = [](const QString &name) {
        return name.contains(QChar(0x00A0)) ? QLatin1Char('\'') + name + QLatin1Char('\'') : name;
    };
    qsizetype width = 0;
    for (const Rule &rule : grammar.rules)
        width = std::max(width, rule.name.size());
    QStringList terminals;
    for (const QString &name : grammar.terminals)
        terminals.append(quoted(name));

    QString html = QStringLiteral("<pre style=\"font-family:'%1',monospace; font-size:16px; white-space:pre-wrap\">"
                                  "G = (N, T, P, s)\n\n").arg(monoFamily());
    html += QStringLiteral("N = {") + coloured(nonterminalColour, grammar.nonterminals.join(QStringLiteral(", ")))
        + QStringLiteral("}\nT = {") + coloured(color::Terminal().name(), terminals.join(QStringLiteral(", ")))
        + QStringLiteral("}\nP = {\n");
    for (const Rule &rule : grammar.rules) {
        html += QStringLiteral("   ") + coloured(nonterminalColour, rule.name)
            + QString(width - rule.name.size(), QLatin1Char(' ')) + QStringLiteral(" -&gt; ");
        for (int i = 0; i < rule.alternatives.size(); ++i) {
            if (i > 0) // long rules get one line per alternative
                html += rule.alternatives.size() > 3
                    ? QLatin1Char('\n') + QString(width + 5, QLatin1Char(' ')) + QStringLiteral("| ")
                    : QStringLiteral("| ");
            if (rule.alternatives[i].symbols.isEmpty())
                html += coloured(color::Epsilon().name(), QStringLiteral("ε")) + QLatin1Char(' ');
            for (const Symbol &symbol : rule.alternatives[i].symbols)
                html += coloured(symbol.nonterminal ? nonterminalColour : color::Terminal().name(), quoted(symbol.name))
                    + QLatin1Char(' ');
        }
        html += QLatin1Char('\n');
    }
    return html + QStringLiteral("}\ns = ") + coloured(nonterminalColour, grammar.start) + QStringLiteral("</pre>");
}

GrammarEditor::GrammarEditor(const Item &item, const ItemStore &store, QWidget *parent)
    : DocumentEditor(item, store, parent)
{
    m_document.load(item.json, item.text("GrammarText"));

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(createToolBar());
    m_splitter = new QSplitter;
    m_splitter->setChildrenCollapsible(false);
    m_splitter->setHandleWidth(4);
    layout->addWidget(m_splitter, 1);

    m_views = new QStackedWidget;
    m_views->addWidget(createTextPage());
    RuleDiagram::Options options;
    options.editableTerminals = true;
    options.rulePrefix = QStringLiteral("N");
    options.createTerminal = [this] {
        int number = 1;
        while (m_document.grammar().terminals.contains(QLatin1Char('T') + QString::number(number)))
            ++number;
        return QString(QLatin1Char('T') + QString::number(number));
    };
    m_diagram = new RuleDiagram(options);
    m_views->addWidget(m_diagram);
    m_splitter->addWidget(m_views);
    m_treePanel = createTreePanel();
    m_splitter->addWidget(m_treePanel);
    m_listPanel = createListPanel();
    m_splitter->addWidget(m_listPanel);
    m_treePanel->hide();
    m_listPanel->hide();

    m_saveTimer = new QTimer(this);
    m_saveTimer->setSingleShot(true);
    m_saveTimer->setInterval(SaveDelay);
    connect(m_saveTimer, &QTimer::timeout, this, &GrammarEditor::save);
    connect(m_textEdit, &QPlainTextEdit::textChanged, this, &GrammarEditor::textEdited);
    connect(m_diagram, &RuleDiagram::edited, this, &GrammarEditor::diagramEdited);
    // the text view has its own undo for typing
    connect(new QShortcut(QKeySequence::Undo, m_diagram, nullptr, nullptr, Qt::WidgetWithChildrenShortcut),
            &QShortcut::activated, this, &GrammarEditor::undo);
    connect(new QShortcut(QKeySequence::Redo, m_diagram, nullptr, nullptr, Qt::WidgetWithChildrenShortcut),
            &QShortcut::activated, this, &GrammarEditor::redo);

    showContent();
    retranslate();
    if (!m_document.word().isEmpty())
        QTimer::singleShot(100, this, [this] { derive(); });
}

// --- user interface ---------------------------------------------------------------------------------

QWidget *GrammarEditor::createToolBar()
{
    auto *bar = new QWidget;
    bar->setObjectName(QStringLiteral("grammarBar"));
    bar->setFixedHeight(48);
    setThemedStyle(bar, QStringLiteral(
        "#grammarBar { background: @ToolBar; border-bottom: 1px solid @Border; }"
        "#grammarBar QLabel, #grammarBar QToolButton { color: @ToolBarText; font-weight: bold; }"
        "#grammarBar QToolButton:disabled { color: @Disabled; }"
        "#grammarBar QToolButton:hover { background: @Hover; }"
        "#grammarBar QToolButton:checked { color: @ToolActive; background: @ToolActiveFill; }"
        "#grammarBar QLineEdit { font-family: @MonoFont; font-size: 16px; padding: 3px 8px; }"));
    auto *row = new QHBoxLayout(bar);
    row->setContentsMargins(8, 0, 8, 0);
    row->setSpacing(2);

    m_grammarLabel = new QLabel;
    m_undoButton = barButton(fa::Undo, "undo");
    m_redoButton = barButton(fa::Repeat, "redo");
    m_modeButton = barButton(glyph::ObjectGroup, "mode");
    m_renameButton = barButton(glyph::Tags, "rename");
    m_fullButton = barButton(glyph::Eye, "fullGrammar");
    m_checkButton = barButton(glyph::CheckCircle, "check");
    m_transformButton = barButton(glyph::Industry, "transform");
    m_convertButton = barButton(glyph::ExternalLink, "convert");
    m_deriveLabel = new QLabel;
    m_randomButton = barButton(fa::Magic, "randomWord");
    m_wordEdit = new QLineEdit;
    m_wordEdit->setObjectName(QStringLiteral("word"));
    m_wordEdit->setPlaceholderText(QStringLiteral("ε"));
    m_wordEdit->setMinimumWidth(110);
    m_wordEdit->setMaximumWidth(220);
    m_lastWordsButton = barButton(glyph::CaretDown, "lastWords");
    m_lastWordsButton->setPopupMode(QToolButton::InstantPopup);
    m_runButton = barButton(fa::Play, "derive");
    m_stepButton = barButton(fa::StepForward, "step");
    m_directionButton = barButton(fa::Play, "direction");
    m_directionButton->setIcon(QIcon());
    m_directionButton->setText(QStringLiteral("L"));
    m_directionButton->setMinimumWidth(32);
    m_listButton = barButton(glyph::List, "derivationList");
    m_listButton->setCheckable(true);

    row->addWidget(m_grammarLabel);
    for (QToolButton *button : {m_undoButton, m_redoButton, m_modeButton, m_renameButton, m_fullButton, m_checkButton,
                                m_transformButton, m_convertButton})
        row->addWidget(button);
    row->addStretch(1);
    row->addWidget(m_deriveLabel);
    row->addWidget(m_randomButton);
    row->addWidget(m_wordEdit, 2);
    for (QToolButton *button : {m_lastWordsButton, m_runButton, m_stepButton, m_directionButton, m_listButton})
        row->addWidget(button);
    row->addStretch(1);

    const auto addMenu = [this](QToolButton *button, void (GrammarEditor::*fill)()) {
        auto *menu = new QMenu(button);
        button->setMenu(menu);
        button->setPopupMode(QToolButton::InstantPopup);
        connect(menu, &QMenu::aboutToShow, this, fill);
    };
    addMenu(m_checkButton, &GrammarEditor::fillCheckMenu);
    addMenu(m_transformButton, &GrammarEditor::fillTransformMenu);
    addMenu(m_convertButton, &GrammarEditor::fillConvertMenu);
    addMenu(m_lastWordsButton, &GrammarEditor::fillLastWordsMenu);

    connect(m_undoButton, &QToolButton::clicked, this, &GrammarEditor::undo);
    connect(m_redoButton, &QToolButton::clicked, this, &GrammarEditor::redo);
    connect(m_modeButton, &QToolButton::clicked, this, [this] { setTextMode(!isTextMode()); });
    connect(m_renameButton, &QToolButton::clicked, this, &GrammarEditor::renameNonterminal);
    connect(m_fullButton, &QToolButton::clicked, this, &GrammarEditor::showFullGrammar);
    connect(m_randomButton, &QToolButton::clicked, this, &GrammarEditor::createRandomWord);
    connect(m_wordEdit, &QLineEdit::textEdited, this, &GrammarEditor::setWord);
    connect(m_wordEdit, &QLineEdit::returnPressed, this, [this] { derive(); });
    connect(m_runButton, &QToolButton::clicked, this, [this] { derive(); });
    connect(m_stepButton, &QToolButton::clicked, this, &GrammarEditor::nextStep);
    connect(m_directionButton, &QToolButton::clicked, this, &GrammarEditor::toggleDirection);
    connect(m_listButton, &QToolButton::clicked, this, &GrammarEditor::setDerivationListVisible);
    return bar;
}

QWidget *GrammarEditor::createTextPage()
{
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    m_textEdit = new GrammarTextEdit;
    layout->addWidget(m_textEdit, 1);

    auto *bar = new QWidget;
    bar->setObjectName(QStringLiteral("statusBar"));
    bar->setMinimumHeight(41);
    setThemedStyle(bar, QStringLiteral("#statusBar { background: @ToolBar; border-top: 1px solid @Border; }"
                                      "#statusBar QLabel { color: @ToolBarText; font-size: 13px; }"));
    auto *row = new QHBoxLayout(bar);
    row->setContentsMargins(10, 4, 10, 4);
    m_statusIcon = new QLabel;
    m_status = new QLabel;
    m_status->setObjectName(QStringLiteral("parseStatus"));
    m_status->setTextFormat(Qt::PlainText);
    m_status->setWordWrap(true);
    row->addWidget(m_statusIcon);
    row->addWidget(m_status, 1);
    layout->addWidget(bar);

    m_help = new QTextBrowser;
    m_help->setFixedHeight(200);
    setThemedStyle(m_help, QStringLiteral("border: none; border-radius: 0; background: @Background; padding: 6px;"));
    layout->addWidget(m_help);
    return page;
}

QWidget *GrammarEditor::createTreePanel()
{
    auto *panel = new QWidget;
    panel->setObjectName(QStringLiteral("treePanel"));
    setThemedStyle(panel, QStringLiteral("#treePanel { background: @Surface; }"));
    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    auto *head = new QHBoxLayout;
    head->setContentsMargins(8, 8, 8, 8);
    m_treeSelect = new QComboBox;
    m_treeSelect->setMinimumWidth(80);
    m_treeSelect->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    auto *close = iconButton(fa::Times, QString());
    head->addWidget(m_treeSelect, 1);
    head->addStretch();
    head->addWidget(close);
    layout->addLayout(head);
    m_treeView = new TreeView;
    layout->addWidget(m_treeView, 1);
    connect(m_treeSelect, &QComboBox::activated, this, [this](int index) {
        m_document.selectTree(index);
        showDerivation();
    });
    connect(close, &QToolButton::clicked, this, [this] { setPanelVisible(m_treePanel, false); });
    return panel;
}

QWidget *GrammarEditor::createListPanel()
{
    auto *panel = new QWidget;
    panel->setObjectName(QStringLiteral("listPanel"));
    setThemedStyle(panel, QStringLiteral("#listPanel { background: @Surface; border-left: 1px solid @Divider; }"));
    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(8, 8, 8, 8);
    auto *head = new QHBoxLayout;
    m_listTitle = new QLabel;
    setThemedStyle(m_listTitle, QStringLiteral("font-family: @DisplayFont; font-size: 18px;"));
    auto *close = iconButton(fa::Times, QString());
    head->addWidget(m_listTitle, 1);
    head->addWidget(close);
    layout->addLayout(head);
    m_list = new QTextBrowser;
    m_list->setObjectName(QStringLiteral("sententialForms"));
    setThemedStyle(m_list, QStringLiteral("border: none; font-family: @MonoFont; font-size: 14px;"));
    layout->addWidget(m_list, 1);
    connect(close, &QToolButton::clicked, this, [this] { setDerivationListVisible(false); });
    return panel;
}

void GrammarEditor::retranslate()
{
    m_grammarLabel->setText(T("KFGEDIT.GRAMMAR") + QLatin1Char(':'));
    m_undoButton->setToolTip(T("UNDO"));
    m_redoButton->setToolTip(T("REDO"));
    m_renameButton->setToolTip(T("KFGEDIT.RENAMENONTERMINAL"));
    m_fullButton->setToolTip(T("KFGEDIT.FULLGRAMMAR"));
    const auto name = [](QToolButton *button, const char *key) {
        button->setText(T(key));
        button->setToolTip(T(key));
    };
    name(m_checkButton, "KFGEDIT.CHECK");
    name(m_transformButton, "KFGEDIT.TRANSFORMATIONS");
    name(m_convertButton, "KFGEDIT.CONVERTS");
    name(m_listButton, "KFGEDIT.SHOWDERIVATIONLIST");
    m_deriveLabel->setText(T("KFGEDIT.DERIVE") + QLatin1Char(':'));
    m_randomButton->setToolTip(T("KFGEDIT.RANDOMWORD"));
    m_runButton->setToolTip(T("KFGEDIT.DERIVE"));
    m_stepButton->setToolTip(T("KFGEDIT.SINGLESTEP"));
    m_directionButton->setToolTip(T("KFGEDIT.LEFTRIGHTDERIVATION"));
    m_listTitle->setText(T("KFGEDIT.SATZFORMLIST"));
    m_help->setHtml(QStringLiteral("<span style=\"font-family:'%1'; font-size:16px\">%2</span>&nbsp; %3")
                        .arg(iconFont(16).family(), QString(QChar(glyph::ArrowUp)), T("KFGEDIT.HOWTO")));
    m_diagram->retranslate();
    showStatus();
    showDerivation();
}

void GrammarEditor::resizeEvent(QResizeEvent *event)
{
    DocumentEditor::resizeEvent(event);
    const auto style = event->size().width() >= WideToolBar ? Qt::ToolButtonTextBesideIcon : Qt::ToolButtonIconOnly;
    for (QToolButton *button : {m_checkButton, m_transformButton, m_convertButton, m_listButton})
        button->setToolButtonStyle(style);
}

void GrammarEditor::addHelpedAction(QMenu *menu, const QString &key, const std::function<void()> &action)
{
    auto *entry = new QWidget;
    auto *row = new QHBoxLayout(entry);
    row->setContentsMargins(4, 0, 4, 0);
    row->setSpacing(0);
    QPushButton *button = textButton(T(key));
    button->setStyleSheet(QStringLiteral("text-align: left;"));
    QToolButton *help = iconButton(glyph::QuestionCircle, QString());
    help->setIcon(icon(glyph::QuestionCircle, color::Primary));
    row->addWidget(button, 1);
    row->addWidget(help);
    auto *widgetAction = new QWidgetAction(menu);
    widgetAction->setDefaultWidget(entry);
    widgetAction->setData(key);
    connect(widgetAction, &QAction::triggered, this, action);
    // triggered after the menu is closed, because the actions may open dialogs
    connect(button, &QPushButton::clicked, menu, [menu, widgetAction] {
        menu->close();
        QTimer::singleShot(0, widgetAction, &QAction::trigger);
    });
    connect(help, &QToolButton::clicked, menu, [this, menu, key] {
        menu->close();
        QTimer::singleShot(0, this, [this, key] {
            showMessage(this, T("DESCRIPTION"), T(key + QStringLiteral("HINT")));
        });
    });
    menu->addAction(widgetAction);
}

void GrammarEditor::fillCheckMenu()
{
    QMenu *menu = m_checkButton->menu();
    menu->clear();
    addHelpedAction(menu, QStringLiteral("KFGEDIT.TRANSFORM.CHECKLL1"), [this] { checkLL1(); });
    addHelpedAction(menu, QStringLiteral("KFGEDIT.TRANSFORM.ISREGULAR"), [this] { checkRegular(); });
}

void GrammarEditor::fillTransformMenu()
{
    static const QList<std::pair<const char *, QString (*)(const QString &)>> transformations{
        {"KFGEDIT.TRANSFORM.TOCNF", convertGrammarToCNF},
        {"KFGEDIT.TRANSFORM.INSERTEPSILON", insertEpsilonGrammar},
        {"KFGEDIT.TRANSFORM.REMOVEEPSILON", removeEpsilonGrammar},
        {"KFGEDIT.TRANSFORM.SIMPLIFY", cleanupGrammar},
        {"KFGEDIT.TRANSFORM.REMOVELOOPS", removeChainsGrammar},
        {"KFGEDIT.TRANSFORM.REMOVELEFTREC", removeLeftRecursionGrammar},
        {"KFGEDIT.TRANSFORM.LEFTFACTOR", leftFactorGrammar},
    };
    QMenu *menu = m_transformButton->menu();
    menu->clear();
    for (const auto &[key, function] : transformations)
        addHelpedAction(menu, QLatin1String(key), [this, function = function] { transform(function); });
}

void GrammarEditor::fillConvertMenu()
{
    QMenu *menu = m_convertButton->menu();
    menu->clear();
    addHelpedAction(menu, QStringLiteral("KFGEDIT.CONVERT.TOREGEX"), [this] { convertToRegex(); });
    addHelpedAction(menu, QStringLiteral("KFGEDIT.CONVERT.TONEA"), [this] {
        const QString grammar = regularGrammar();
        if (!grammar.isEmpty())
            convertToAutomaton(QStringLiteral("G => NEA"), AutomatonType::NEA,
                               [grammar] { return regularGrammarToNEA(grammar); });
    });
    addHelpedAction(menu, QStringLiteral("KFGEDIT.CONVERT.TONKA"), [this] {
        if (requireValidGrammar())
            convertToAutomaton(QStringLiteral("G => NKA"), AutomatonType::NKA,
                               [this] { return contextFreeGrammarToNKA(m_document.text()); });
    });
    if (!isTextMode())
        menu->addAction(T("KFGEDIT.CONVERT.DOWNLOADSYNTAXPNG"), this, &GrammarEditor::exportSyntaxImage);
    if (m_document.hasTrees())
        menu->addAction(T("KFGEDIT.CONVERT.DOWNLOADDERIVATIONPNG"), this, &GrammarEditor::exportTreeImage);
}

void GrammarEditor::fillLastWordsMenu()
{
    QMenu *menu = m_lastWordsButton->menu();
    menu->clear();
    for (const QString &word : m_document.lastWords()) {
        QString label = word.isEmpty() ? QStringLiteral("ε") : word;
        menu->addAction(label.replace(QLatin1Char('&'), QStringLiteral("&&")), this, [this, word] { setWord(word); });
    }
}

// --- content ----------------------------------------------------------------------------------------

bool GrammarEditor::isTextMode() const { return m_views->currentIndex() == 0; }

void GrammarEditor::setTextMode(bool textMode)
{
    if (textMode == isTextMode())
        return;
    m_diagram->commitEditing();
    if (!requireValidGrammar()) // a diagram of an invalid text would replace it by nothing
        return;
    m_views->setCurrentIndex(textMode ? 0 : 1);
    m_modeButton->setIcon(icon(textMode ? glyph::ObjectGroup : glyph::Font, color::ToolBarText));
    applyText(bnfToText(m_document.grammar()));
    showStatus();
    m_views->currentWidget()->setFocus();
    if (!m_document.word().isEmpty() && !m_document.hasTrees())
        derive(true);
}

void GrammarEditor::textEdited()
{
    // new colours are reported as a change, too, even while the diagram is shown
    if (m_updating || !isTextMode())
        return;
    QTextDocument *text = m_textEdit->document();
    if (text->characterCount() > 1 && m_textEdit->toPlainText().contains(QChar(0x03B5))) {
        m_updating = true;
        QTextCursor match = text->find(QStringLiteral("ε"));
        for (; !match.isNull(); match = text->find(QStringLiteral("ε"), match))
            match.insertText(QStringLiteral("EPSILON"));
        m_updating = false;
    }
    const QString content = m_textEdit->toPlainText();
    if (content == m_document.text())
        return; // only the colours changed
    m_document.setText(content);
    m_document.addUndoStep();
    contentChanged();
}

void GrammarEditor::diagramEdited()
{
    if (m_updating)
        return;
    Grammar grammar;
    grammar.rules = m_diagram->rules();
    m_document.setText(bnfToText(grammar));
    m_document.addUndoStep();
    contentChanged();
    if (!m_document.word().isEmpty() && m_document.isValid() && !m_document.hasTrees())
        derive(true);
}

void GrammarEditor::applyText(const QString &text)
{
    m_document.addUndoStep();
    m_document.setText(text);
    m_document.addUndoStep();
    showContent();
    contentChanged();
}

void GrammarEditor::showContent()
{
    m_updating = true;
    m_textEdit->replaceText(m_document.text());
    if (!isTextMode() && m_document.isValid())
        m_diagram->setRules(m_document.grammar().rules);
    m_wordEdit->setText(m_document.word());
    m_updating = false;
    showStatus();
    showDerivation();
}

void GrammarEditor::contentChanged()
{
    showStatus();
    showDerivation();
    m_modified = true;
    m_saveTimer->start();
}

void GrammarEditor::showStatus()
{
    const bool valid = m_document.isValid();
    m_statusIcon->setPixmap(icon(valid ? fa::Check : glyph::Bug, color::ToolBarText).pixmap(16, 16));
    m_status->setText(valid ? T("KFGEDIT.VALIDGRAMMAR") : m_document.parseError());
    m_modeButton->setToolTip(T(isTextMode() ? "KFGEDIT.DIAGRAMMODE" : "KFGEDIT.TEXTMODE"));
    m_undoButton->setEnabled(m_document.canUndo());
    m_redoButton->setEnabled(m_document.canRedo());
    m_lastWordsButton->setVisible(m_document.lastWords().size() > 1);
    if (valid) {
        const Grammar &grammar = m_document.grammar();
        m_textEdit->setSymbols(grammar.nonterminals, grammar.terminals);
        m_diagram->setTerminals(grammar.terminals);
    }
}

void GrammarEditor::save()
{
    m_diagram->commitEditing();
    m_saveTimer->stop();
    if (!m_modified)
        return;
    m_modified = false;
    m_item.json = m_document.toJson();
    m_item.setText("GrammarText", m_document.text());
    store();
}

void GrammarEditor::undo()
{
    m_diagram->commitEditing();
    if (!m_document.canUndo())
        return;
    m_document.undo();
    showContent();
    contentChanged();
}

void GrammarEditor::redo()
{
    m_diagram->commitEditing();
    if (!m_document.canRedo())
        return;
    m_document.redo();
    showContent();
    contentChanged();
}

bool GrammarEditor::requireValidGrammar()
{
    m_diagram->commitEditing();
    if (m_document.isValid())
        return true;
    showMessage(this, T("HINT"), T("KFGEDIT.HASSTILLERRORS"));
    return false;
}

void GrammarEditor::renameNonterminal()
{
    if (!requireValidGrammar() || m_document.grammar().rules.isEmpty())
        return;
    QDialog dialog(this);
    dialog.setWindowTitle(T("KFGEDIT.RENAMENONTERMINAL"));
    dialog.setMinimumWidth(340);
    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(24, 20, 24, 16);
    layout->setSpacing(10);
    auto *title = new QLabel(T("KFGEDIT.RENAMENONTERMINAL"));
    setThemedStyle(title, QStringLiteral("font-family: @DisplayFont; font-size: 21px;"));
    layout->addWidget(title);
    layout->addWidget(new QLabel(T("KFGEDIT.OLDNONTERMINAL")));
    auto *oldName = new QComboBox;
    for (const Rule &rule : m_document.grammar().rules)
        oldName->addItem(rule.name);
    layout->addWidget(oldName);
    layout->addWidget(new QLabel(T("KFGEDIT.NEWNONTERMINAL")));
    auto *newName = new QLineEdit;
    newName->setFocus();
    layout->addWidget(newName);
    auto *buttons = new QHBoxLayout;
    buttons->addStretch();
    QPushButton *cancel = textButton(T("CANCEL"));
    cancel->setAutoDefault(false);
    QPushButton *ok = textButton(T("SAVE"), true);
    ok->setDefault(true);
    ok->setEnabled(false);
    buttons->addWidget(cancel);
    buttons->addWidget(ok);
    layout->addLayout(buttons);
    connect(newName, &QLineEdit::textChanged, ok, [ok](const QString &text) { ok->setEnabled(!text.trimmed().isEmpty()); });
    connect(cancel, &QPushButton::clicked, &dialog, &QDialog::reject);
    connect(ok, &QPushButton::clicked, &dialog, &QDialog::accept);
    if (dialog.exec() != QDialog::Accepted)
        return;
    m_document.addUndoStep();
    m_document.renameNonterminal(oldName->currentText(), newName->text().trimmed());
    m_document.addUndoStep();
    showContent();
    contentChanged();
}

void GrammarEditor::showFullGrammar()
{
    m_diagram->commitEditing();
    showHtmlDialog(this, T("KFGEDIT.FULLGRAMMAR"), fullGrammarHtml(m_document.grammar()), {620, 520});
}

// --- derivation -------------------------------------------------------------------------------------

void GrammarEditor::setPanelVisible(QWidget *panel, bool visible)
{
    if (panel->isHidden() != visible)
        return;
    panel->setVisible(visible);
    // proportions of the original: the tree gets most of the space
    const int width = m_splitter->width();
    const bool list = !m_listPanel->isHidden();
    if (m_treePanel->isHidden())
        m_splitter->setSizes({width / 2, 0, list ? width / 2 : 0});
    else if (list)
        m_splitter->setSizes({width * 30 / 100, width * 40 / 100, width * 30 / 100});
    else
        m_splitter->setSizes({width / 3, width * 2 / 3, 0});
}

void GrammarEditor::setDerivationListVisible(bool visible)
{
    m_listButton->setChecked(visible);
    setPanelVisible(m_listPanel, visible);
}

void GrammarEditor::setWord(const QString &word)
{
    m_document.setWord(word);
    if (m_wordEdit->text() != word)
        m_wordEdit->setText(word);
    contentChanged();
}

void GrammarEditor::createRandomWord()
{
    m_diagram->commitEditing();
    if (m_document.isValid())
        setWord(randomWord(m_document.grammar().rules).join(QString()));
}

void GrammarEditor::derive(bool silent)
{
    m_diagram->commitEditing();
    if (!m_document.isValid()) {
        if (!silent)
            requireValidGrammar();
        return;
    }
    if (m_document.grammar().rules.isEmpty())
        return;
    setPanelVisible(m_treePanel, true);
    const QString word = m_document.word().toHtmlEscaped();
    QString title, message;
    try {
        if (!m_document.parseWord()) {
            title = T("HINT");
            message = T("KFGEDIT.TOOMANYTREES", {{QStringLiteral("INPUT"), word}});
        }
    } catch (const Error &error) {
        title = T("ERROR");
        message = T("KFGEDIT.DERIVEERROR", {{QStringLiteral("INPUT"), word}}) + QStringLiteral("<br><pre>")
            + error.text.toHtmlEscaped() + QStringLiteral("</pre>");
    }
    contentChanged(); // the list of words
    if (!silent && !message.isEmpty())
        showMessage(this, title, message);
}

void GrammarEditor::nextStep()
{
    if (!m_document.hasTrees())
        derive();
    m_document.nextStep();
    showDerivation();
}

void GrammarEditor::toggleDirection()
{
    m_document.setRightmost(!m_document.isRightmost());
    m_directionButton->setText(m_document.isRightmost() ? QStringLiteral("R") : QStringLiteral("L"));
    showDerivation();
}

void GrammarEditor::showDerivation()
{
    const bool hasTrees = m_document.hasTrees();
    m_treeSelect->setVisible(hasTrees);
    if (!hasTrees) {
        m_treeView->clear();
        m_list->clear();
        return;
    }
    const QString total =
        m_document.hasTooManyTrees() ? QStringLiteral("?") : QString::number(m_document.treeCount());
    const auto name = [&total](int number) {
        return T("KFGEDIT.TREESELECT", {{QStringLiteral("INDEX"), QString::number(number)}, {QStringLiteral("TOTAL"), total}})
            .simplified();
    };
    // there may be thousands of trees: fill the list only if it changes
    if (m_treeSelect->count() != m_document.treeCount() || m_treeSelect->itemText(0) != name(1)) {
        QStringList names;
        for (int i = 1; i <= m_document.treeCount(); ++i)
            names.append(name(i));
        m_treeSelect->clear();
        m_treeSelect->addItems(names);
    }
    m_treeSelect->setCurrentIndex(m_document.treeIndex());
    m_treeView->setTree(m_document.tree());
    m_list->setHtml(stepsHtml(m_document.steps()));
}

// --- checks and conversions -------------------------------------------------------------------------

void GrammarEditor::checkLL1()
{
    if (!requireValidGrammar())
        return;
    try {
        showLL1Dialog(this, flaci::checkLL1(m_document.grammar()));
    } catch (const Error &error) {
        showError(this, error.text);
    }
}

void GrammarEditor::checkRegular()
{
    if (!requireValidGrammar())
        return;
    try {
        const RegularResult result = isGrammarRegular(m_document.text());
        showMessage(this, T("RESULT"),
                    result.regular ? T(result.left ? "KFGEDIT.ISLEFTREGULAR" : "KFGEDIT.ISRIGHTREGULAR")
                                   : T("KFGEDIT.ISNOTREGULAR") + QStringLiteral("<br><pre>")
                                         + result.failedProduction.toHtmlEscaped() + QStringLiteral("</pre>"));
    } catch (const Error &error) {
        showError(this, error.text);
    }
}

void GrammarEditor::transform(QString (*function)(const QString &))
{
    if (!requireValidGrammar())
        return;
    try {
        applyText(function(m_document.text()));
    } catch (const Error &error) {
        showError(this, error.text);
    }
}

QString GrammarEditor::regularGrammar()
{
    if (!requireValidGrammar())
        return {};
    try {
        const RegularResult result = isGrammarRegular(m_document.text());
        if (result.regular)
            return result.left ? leftRegularToRightRegular(m_document.text()) : m_document.text();
        showMessage(this, T("ERROR"), T("KFGEDIT.CANNOTTRANSORMWITHOUTREGULAR"));
    } catch (const Error &error) {
        showError(this, error.text);
    }
    return {};
}

void GrammarEditor::convertToRegex()
{
    const QString grammar = regularGrammar();
    if (grammar.isEmpty())
        return;
    save();
    try {
        const QString regex = eaToRegex(regularGrammarToNEA(grammar));
        const QString text = T("AUTOEDIT.TRANSFORM.EATOREGEXPTEXT",
                               {{QStringLiteral("REGEXP"), QStringLiteral("<b>") + regex.toHtmlEscaped() + QStringLiteral("</b>")}});
        if (confirm(this, T("REGEXPEDIT.REGEXP"), text, T("REGEXPEDIT.OPENIN"), T("OK"))) {
            Storage::instance().setValue(QStringLiteral("regExpEditInput"), regex);
            Navigator::instance().open(ModuleId::RegExp, regex);
        }
    } catch (const Error &error) {
        showError(this, error.text);
    }
}

void GrammarEditor::convertToAutomaton(const QString &name, AutomatonType type,
                                       const std::function<Automaton()> &convert)
{
    save();
    try {
        Item item;
        item.name = name;
        item.setText("Type", typeName(type));
        item.json = autoLayout(convert()).toJsonString();
        Navigator::instance().open(ModuleId::Automata, ItemStore::automata().add(item).id);
    } catch (const Error &error) {
        showError(this, error.text);
    }
}

void GrammarEditor::exportSyntaxImage()
{
    m_diagram->commitEditing();
    saveImage(this, fileNameFor(m_item.name + QStringLiteral("_Syntax.png")),
              RuleDiagram::toImage(m_diagram->rules(), true, devicePixelRatioF()));
}

void GrammarEditor::exportTreeImage()
{
    try {
        saveImage(this, fileNameFor(m_item.name + QStringLiteral("_Derivation.png")),
                  treeImage(m_document.tree(), devicePixelRatioF()));
    } catch (const Error &error) {
        showError(this, error.text);
    }
}

} // namespace flaci::gui
