#include "compilereditor.h"
#include "codeeditor.h"
#include "core/i18n.h"
#include "core/storage.h"
#include "generator/generator.h"
#include "gui/dialogs.h"
#include "gui/rulediagram.h"
#include "gui/sound.h"
#include "gui/theme.h"
#include "panels.h"
#include "readonlydiagram.h"
#include "tokenlist.h"

#include <QClipboard>
#include <QComboBox>
#include <QGraphicsDropShadowEffect>
#include <QJsonArray>
#include <QLabel>
#include <QPushButton>
#include <QResizeEvent>
#include <QShortcut>
#include <QSplitter>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace flaci::gui {

namespace {

constexpr int SaveDelay = 2000;
constexpr int HistorySize = 50;
constexpr int WideLayout = 1250; ///< narrower editors hide the captions of some buttons
constexpr char16_t PlayGlyph = 0xf152, DownGlyph = 0xf150, UpGlyph = 0xf151;
const QString PanelSizeKey = QStringLiteral("sAttributePanelSize");
const QString IgnoreToken = QStringLiteral("IGNORE");
const QString EofToken = QStringLiteral("EOF");

/// Content that can be undone.
struct Snapshot {
    QJsonArray bnf;
    QJsonArray lex;
    QString globalCode;
    bool operator==(const Snapshot &) const = default;
};

} // namespace

struct CompilerEditor::Private {
    CompilerEditor *q;
    CompilerDefinition definition; ///< the grammar is updated by snapshots
    QString globalCode;

    QList<Snapshot> history;
    qsizetype current = 0;
    bool restoring = false;

    // result of the last build
    QString code;
    QString buildOutput;
    generator::ParseTable table;
    bool outdated = true;
    generator::ScriptRunner runner;
    bool hasSound = false;

    QTimer codeTimer; ///< delays the undo step while code is typed
    QTimer saveTimer;

    TokenList *tokens = nullptr;
    RuleDiagram *diagram = nullptr;
    CodeEditor *codeEditor = nullptr;
    QVBoxLayout *ruleArea = nullptr;
    TestPanel *scannerTest = nullptr;
    TestPanel *compilerTest = nullptr;
    ParseTablePanel *parseTable = nullptr;
    QWidget *hints = nullptr;
    QPlainTextEdit *hintText = nullptr;

    QPushButton *addToken = nullptr, *openScannerTest = nullptr, *addRule = nullptr, *openHints = nullptr;
    QPushButton *undoButton = nullptr, *redoButton = nullptr, *openTable = nullptr, *openCompilerTest = nullptr;
    QPushButton *close = nullptr, *smaller = nullptr, *larger = nullptr;
    QComboBox *generatorChoice = nullptr;
    QLabel *codeTitle = nullptr;
    int codePanelSize = 0; ///< 0 to 2

    explicit Private(CompilerEditor *editor, const CompilerDefinition &source) : q(editor), definition(source) {}

    // --- content ---

    Snapshot snapshot() const
    {
        Grammar grammar;
        grammar.rules = diagram->rules();
        grammar.lex = tokens->tokens();
        return {grammar.rulesToJson(), grammar.lexToJson(), globalCode};
    }

    QJsonObject grammarJson() const
    {
        const Snapshot content = snapshot();
        QJsonObject grammar = definition.grammar; // keeps members unknown to the editor
        QJsonObject lex = grammar.value(QLatin1String("lex")).toObject();
        lex.insert(QStringLiteral("rules"), content.lex);
        grammar.insert(QStringLiteral("lex"), lex);
        grammar.insert(QStringLiteral("bnf"), content.bnf);
        if (!content.globalCode.isEmpty() || grammar.contains(QLatin1String("globalCode")))
            grammar.insert(QStringLiteral("globalCode"), content.globalCode);
        return grammar;
    }

    void load(const Snapshot &content)
    {
        restoring = true;
        tokens->setTokens(Grammar::lexFromJson(content.lex));
        diagram->setTerminals(terminalNames());
        diagram->setRules(Grammar::rulesFromJson(content.bnf));
        globalCode = content.globalCode;
        restoring = false;
        showCode();
    }

    QStringList terminalNames() const
    {
        QStringList names;
        for (const LexRule &token : tokens->tokens())
            if (token.name != IgnoreToken && !names.contains(token.name))
                names.append(token.name);
        if (!names.contains(EofToken))
            names.append(EofToken);
        return names;
    }

    // --- undo and saving ---

    void scheduleSave()
    {
        if (!definition.preset)
            saveTimer.start();
    }

    void makeUndoStep()
    {
        codeTimer.stop();
        if (restoring || definition.preset)
            return;
        const Snapshot content = snapshot();
        if (!history.isEmpty() && content == history[current])
            return;
        history.resize(history.isEmpty() ? 0 : current + 1);
        history.append(content);
        if (history.size() > HistorySize)
            history.removeFirst();
        current = history.size() - 1;
        outdated = true;
        if (history.size() > 1)
            scheduleSave();
        updateActions();
    }

    void commitEditing()
    {
        tokens->commitEditing();
        diagram->commitEditing();
        makeUndoStep();
    }

    void goTo(qsizetype step)
    {
        commitEditing(); // may have dropped the steps to redo
        if (step < 0 || step >= history.size() || step == current)
            return;
        current = step;
        load(history[current]);
        outdated = true;
        scheduleSave();
        updateActions();
    }
    void undo()
    {
        commitEditing();
        goTo(current - 1);
    }
    void redo() { goTo(current + 1); }

    void save()
    {
        saveTimer.stop();
        build();
        emit q->changed();
    }

    // --- generator ---

    void build()
    {
        if (!outdated)
            return;
        outdated = false;
        code.clear();
        buildOutput.clear();
        table = {};
        const QJsonObject grammar = grammarJson();
        try {
            if (definition.generator == QLatin1String("LL1")) {
                code = generator::generateLL1(grammar);
            } else {
                const generator::Result result = generator::generateLALR(grammar);
                code = result.code;
                table = result.parseTable;
                if (result.conflicts > 0)
                    buildOutput = T("ERRORS.LALR1GENERATORCONFLICTS") + QLatin1String("\n\n") + result.log;
            }
        } catch (const Error &error) {
            buildOutput = error.text;
        }
        showBuildResult();
    }

    void showBuildResult()
    {
        openHints->setVisible(!buildOutput.isEmpty());
        hintText->setPlainText(buildOutput);
        if (buildOutput.isEmpty())
            hints->hide();
        openTable->setEnabled(!table.rows.isEmpty());
        if (parseTable->isVisibleTo(q))
            parseTable->setTable(table);
    }

    void runScanner()
    {
        prepareRun();
        QString output;
        if (code.isEmpty()) {
            output = buildOutput
                + QLatin1String("\nMaybe a regular expression in your tokens is invalid.\n"
                                "Check for proper escape sequences.");
        } else {
            output = execute([this] { return runner.scan(code, definition.lastInput); });
        }
        scannerTest->setOutput(output);
    }

    void runCompiler()
    {
        prepareRun();
        compilerTest->setOutput(code.isEmpty() ? buildOutput
                                               : execute([this] { return runner.parse(code, definition.lastInput); }));
    }

    void prepareRun()
    {
        commitEditing();
        build();
    }

    /// Result or error text, preceded by the messages of alert().
    template <typename Function> QString execute(Function function)
    {
        QGuiApplication::setOverrideCursor(Qt::WaitCursor);
        QString output;
        try {
            output = function();
        } catch (const Error &error) {
            output = error.text;
        }
        QGuiApplication::restoreOverrideCursor();
        hasSound = hasSound || !runner.sound().isEmpty();
        if (hasSound)
            playSound(runner.sound());
        if (!runner.copiedText().isNull())
            QGuiApplication::clipboard()->setText(runner.copiedText());
        for (const generator::ScriptFile &file : runner.files())
            saveFile(codeEditor, fileNameFor(file.name), QString(), file.data);
        QStringList lines = runner.alerts();
        lines.append(output);
        return lines.join(QLatin1Char('\n'));
    }

    // --- view ---

    void showCode()
    {
        const RuleSelection selection = diagram->selection();
        QString text = globalCode, placeholder;
        if (selection.alternative >= 0) {
            const Alternative &alternative = diagram->rules()[selection.rule].alternatives[selection.alternative];
            text = alternative.action;
            QStringList values;
            for (qsizetype i = 1; i <= alternative.symbols.size(); ++i)
                values.append(QLatin1Char('$') + QString::number(i));
            placeholder = QLatin1String("$$ = ")
                + (values.isEmpty() ? QStringLiteral("''") : values.join(QLatin1String(" + "))) + QLatin1Char(';');
        }
        codeEditor->setPlaceholderText(placeholder);
        codeEditor->showText(text);
        showCodeTitle();
    }

    void showCodeTitle()
    {
        const QString alternative = diagram->selectedAlternativeText();
        codeTitle->setText(alternative.isEmpty() ? T("TDIAG.GLOBALCODE")
                                                 : T("TDIAG.SATTRIBUTEFOR") + QLatin1Char(' ') + alternative);
    }

    void codeEdited()
    {
        const QString text = codeEditor->toPlainText();
        if (const RuleSelection selection = diagram->selection(); selection.alternative >= 0) {
            restoring = true; // the undo step follows when typing pauses
            diagram->setAction(selection, text);
            restoring = false;
        } else {
            globalCode = text;
        }
        outdated = true;
        codeTimer.start();
    }

    void setCodePanelSize(int size)
    {
        codePanelSize = std::clamp(size, 0, 2);
        ruleArea->setStretch(1, 75 - 25 * codePanelSize);
        ruleArea->setStretch(2, 25 + 25 * codePanelSize);
        smaller->setVisible(codePanelSize > 0);
        larger->setVisible(codePanelSize < 2);
    }

    void showPanel(QWidget *panel)
    {
        for (QWidget *other : {static_cast<QWidget *>(scannerTest), static_cast<QWidget *>(compilerTest),
                               static_cast<QWidget *>(parseTable)})
            other->setVisible(other == panel);
        openScannerTest->setVisible(panel != scannerTest);
        openCompilerTest->setVisible(panel != compilerTest);
        openTable->setVisible(panel != parseTable);
        // the close button of a panel on the right takes the place of the one of the editor
        close->setVisible(!panel || panel == scannerTest);
        scannerTest->setInput(definition.lastInput);
        compilerTest->setInput(definition.lastInput);
        if (panel == parseTable) {
            prepareRun();
            parseTable->setTable(table);
        }
    }

    void updateActions()
    {
        undoButton->setEnabled(current > 0);
        redoButton->setEnabled(current + 1 < history.size());
    }

    void updateCaptions()
    {
        const bool wide = q->width() >= WideLayout;
        openScannerTest->setText(wide ? T("TDIAG.TESTSCANNER") : QString());
        openTable->setText(wide ? T("TDIAG.PARSERTABLE") : QString());
        openCompilerTest->setText(wide ? T("TDIAG.TESTCOMPILER") : QString());
    }

    void placeHints()
    {
        const int width = q->width() / 2;
        hints->setGeometry((q->width() - width) / 2, 48, width, std::min(360, q->height() - 60));
    }

    QWidget *createTokenArea();
    QWidget *createRuleArea();
    void createHints();
    void connectAll();
};

QWidget *CompilerEditor::Private::createTokenArea()
{
    auto *area = new QWidget;
    auto *layout = new QVBoxLayout(area);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    auto *bar = new ToolBar(color::Primary, 48);
    bar->addLabel(QStringLiteral("Scanner:"));
    addToken = bar->addButton(fa::Plus);
    addToken->setObjectName(QStringLiteral("addToken"));
    bar->addStretch();
    openScannerTest = bar->addButton(PlayGlyph);
    openScannerTest->setObjectName(QStringLiteral("openScannerTest"));
    layout->addWidget(bar);
    tokens = new TokenList;
    layout->addWidget(tokens, 1);
    return area;
}

QWidget *CompilerEditor::Private::createRuleArea()
{
    auto *area = new QWidget;
    ruleArea = new QVBoxLayout(area);
    ruleArea->setContentsMargins(0, 0, 0, 0);
    ruleArea->setSpacing(0);

    auto *bar = new ToolBar(color::PrimaryDark, 48);
    bar->addLabel(QStringLiteral("Parser:"));
    addRule = bar->addButton(fa::Plus);
    addRule->setObjectName(QStringLiteral("addRule"));
    openHints = bar->addButton(fa::Warning);
    openHints->setObjectName(QStringLiteral("openHints"));
    openHints->hide();
    bar->addStretch();
    undoButton = bar->addButton(fa::Undo);
    undoButton->setObjectName(QStringLiteral("undo"));
    redoButton = bar->addButton(fa::Repeat);
    redoButton->setObjectName(QStringLiteral("redo"));
    bar->addStretch();
    generatorChoice = new QComboBox;
    generatorChoice->setObjectName(QStringLiteral("generator"));
    generatorChoice->addItem(QStringLiteral("LALR(1)"), QStringLiteral("LALR"));
    generatorChoice->addItem(QStringLiteral("LL(1)"), QStringLiteral("LL1"));
    generatorChoice->setCurrentIndex(definition.generator == QLatin1String("LL1") ? 1 : 0);
    bar->addWidget(generatorChoice);
    openTable = bar->addButton(fa::Table);
    openTable->setObjectName(QStringLiteral("openTable"));
    openCompilerTest = bar->addButton(PlayGlyph);
    openCompilerTest->setObjectName(QStringLiteral("openCompilerTest"));
    close = bar->addButton(fa::Times);
    close->setObjectName(QStringLiteral("closeEditor"));
    ruleArea->addWidget(bar);

    RuleDiagram::Options options;
    options.createTerminal = [this] { return tokens->addToken(); };
    diagram = new RuleDiagram(options);
    ruleArea->addWidget(diagram);

    auto *codeArea = new QWidget;
    auto *codeLayout = new QVBoxLayout(codeArea);
    codeLayout->setContentsMargins(0, 0, 0, 0);
    codeLayout->setSpacing(0);
    auto *codeBar = new ToolBar(color::PrimaryDark, 40);
    codeTitle = codeBar->addLabel();
    QSizePolicy titlePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred); // long alternatives are cut off
    titlePolicy.setHorizontalStretch(1);
    codeTitle->setSizePolicy(titlePolicy);
    smaller = codeBar->addButton(DownGlyph);
    smaller->setObjectName(QStringLiteral("smallerCode"));
    larger = codeBar->addButton(UpGlyph);
    larger->setObjectName(QStringLiteral("largerCode"));
    codeLayout->addWidget(codeBar);
    codeEditor = new CodeEditor(CodeEditor::Language::JavaScript);
    codeEditor->setObjectName(QStringLiteral("codeEditor"));
    codeLayout->addWidget(codeEditor, 1);
    ruleArea->addWidget(codeArea);
    // only the stretch factors decide about the heights
    for (QWidget *part : {static_cast<QWidget *>(diagram), codeArea}) {
        part->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);
        part->setMinimumHeight(90);
    }
    return area;
}

void CompilerEditor::Private::createHints()
{
    hints = new QFrame(q);
    hints->setObjectName(QStringLiteral("hints"));
    hints->setStyleSheet(QStringLiteral("#hints { background: white; }"));
    auto *shadow = new QGraphicsDropShadowEffect(hints);
    shadow->setBlurRadius(16);
    shadow->setOffset(0, 3);
    shadow->setColor(QColor(0, 0, 0, 110));
    hints->setGraphicsEffect(shadow);
    auto *layout = new QVBoxLayout(hints);
    layout->setContentsMargins(20, 6, 6, 16);
    QToolButton *closeHints = iconButton(fa::Times, QString());
    QObject::connect(closeHints, &QToolButton::clicked, hints, &QWidget::hide);
    layout->addWidget(closeHints, 0, Qt::AlignRight);
    hintText = new QPlainTextEdit;
    hintText->setObjectName(QStringLiteral("buildOutput"));
    hintText->setReadOnly(true);
    hintText->setStyleSheet(QStringLiteral("border: none; font-family: Consolas, monospace;"));
    layout->addWidget(hintText);
    hints->hide();
}

void CompilerEditor::Private::connectAll()
{
    connect(tokens, &TokenList::renamed, q, [this](const QString &name, const QString &newName) {
        restoring = true; // one undo step for token and rules
        diagram->replaceTerminal(name, newName);
        restoring = false;
    });
    connect(tokens, &TokenList::edited, q, [this] {
        diagram->setTerminals(terminalNames());
        makeUndoStep();
        showCode();
    });
    connect(diagram, &RuleDiagram::edited, q, [this] {
        makeUndoStep();
        if (!restoring)
            showCode();
    });
    connect(diagram, &RuleDiagram::selectionChanged, q, [this] {
        if (codeTimer.isActive())
            makeUndoStep();
        if (!restoring)
            showCode();
    });
    connect(codeEditor, &QPlainTextEdit::textChanged, q, [this] { codeEdited(); });
    connect(&codeTimer, &QTimer::timeout, q, [this] { makeUndoStep(); });
    connect(&saveTimer, &QTimer::timeout, q, [this] { save(); });

    connect(addToken, &QPushButton::clicked, q, [this] { tokens->addToken(); });
    connect(addRule, &QPushButton::clicked, q, [this] { diagram->addRule(); });
    connect(undoButton, &QPushButton::clicked, q, [this] { undo(); });
    connect(redoButton, &QPushButton::clicked, q, [this] { redo(); });
    for (const auto &[keys, action] : {std::pair{QKeySequence::Undo, &Private::undo}, {QKeySequence::Redo, &Private::redo}}) {
        auto *shortcut = new QShortcut(keys, q, nullptr, nullptr, Qt::WidgetWithChildrenShortcut);
        connect(shortcut, &QShortcut::activated, q, [this, action = action] { (this->*action)(); });
    }

    const auto resizeCode = [this](int change) {
        setCodePanelSize(codePanelSize + change);
        Storage::instance().setValue(PanelSizeKey, QString::number(codePanelSize));
    };
    connect(smaller, &QPushButton::clicked, q, [resizeCode] { resizeCode(-1); });
    connect(larger, &QPushButton::clicked, q, [resizeCode] { resizeCode(1); });
    connect(generatorChoice, &QComboBox::currentIndexChanged, q, [this] {
        definition.generator = generatorChoice->currentData().toString();
        outdated = true;
        build();
        if (table.rows.isEmpty() && parseTable->isVisibleTo(q))
            showPanel(nullptr);
        scheduleSave();
    });

    connect(openHints, &QPushButton::clicked, q, [this] {
        placeHints();
        hints->setVisible(!hints->isVisible());
        hints->raise();
    });
    connect(openScannerTest, &QPushButton::clicked, q, [this] { showPanel(scannerTest); });
    connect(openCompilerTest, &QPushButton::clicked, q, [this] { showPanel(compilerTest); });
    connect(openTable, &QPushButton::clicked, q, [this] { showPanel(parseTable); });
    for (SidePanel *panel : {static_cast<SidePanel *>(scannerTest), static_cast<SidePanel *>(compilerTest),
                             static_cast<SidePanel *>(parseTable)})
        connect(panel, &SidePanel::closed, q, [this] { showPanel(nullptr); });
    for (TestPanel *panel : {scannerTest, compilerTest}) {
        connect(panel, &TestPanel::inputEdited, q, [this, panel] {
            definition.lastInput = panel->input();
            scheduleSave();
        });
    }
    connect(scannerTest, &TestPanel::run, q, [this] { runScanner(); });
    connect(compilerTest, &TestPanel::run, q, [this] { runCompiler(); });
    connect(close, &QPushButton::clicked, q, [this] {
        q->saveNow();
        emit q->closeRequested();
    });
}

CompilerEditor::CompilerEditor(const CompilerDefinition &definition, QWidget *parent)
    : QWidget(parent), d(std::make_unique<Private>(this, definition))
{
    for (QTimer *timer : {&d->codeTimer, &d->saveTimer}) {
        timer->setSingleShot(true);
        timer->setInterval(SaveDelay);
    }
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    auto *splitter = new QSplitter;
    splitter->setChildrenCollapsible(false);
    splitter->setHandleWidth(3);
    layout->addWidget(splitter);

    d->scannerTest = new TestPanel("TDIAG.TESTSCANNER", "TDIAG.SCAN", false);
    d->scannerTest->setObjectName(QStringLiteral("scannerTest"));
    d->compilerTest = new TestPanel("TDIAG.TESTCOMPILER", "TDIAG.COMPILE", true);
    d->compilerTest->setObjectName(QStringLiteral("compilerTest"));
    d->parseTable = new ParseTablePanel;
    QWidget *tokenArea = d->createTokenArea();
    QWidget *ruleArea = d->createRuleArea();
    for (QWidget *panel : {tokenArea, static_cast<QWidget *>(d->scannerTest), ruleArea,
                           static_cast<QWidget *>(d->compilerTest), static_cast<QWidget *>(d->parseTable)}) {
        splitter->addWidget(panel);
        splitter->setStretchFactor(splitter->count() - 1, panel == ruleArea ? 1 : 0);
        panel->setMinimumWidth(panel == ruleArea ? 360 : 260);
    }
    splitter->setSizes({320, 320, 800, 320, 420});
    d->createHints();

    const QJsonObject &grammar = d->definition.grammar;
    const Snapshot content{grammar.value(QLatin1String("bnf")).toArray(),
                           grammar.value(QLatin1String("lex")).toObject().value(QLatin1String("rules")).toArray(),
                           grammar.value(QLatin1String("globalCode")).toString()};
    d->load(content);
    d->history = {d->snapshot()};
    d->connectAll();
    d->setCodePanelSize(Storage::instance().value(PanelSizeKey).toInt());
    d->showPanel(nullptr);
    if (d->definition.preset) {
        d->tokens->setReadOnly(true);
        d->codeEditor->setReadOnly(true);
        d->generatorChoice->setEnabled(false);
        d->addToken->hide();
        d->addRule->hide();
        d->undoButton->hide();
        d->redoButton->hide();
        new ReadOnlyDiagram(d->diagram);
    }
    d->updateActions();
    retranslate();
    d->build();
}

CompilerEditor::~CompilerEditor()
{
    if (d->hasSound)
        playSound({});
    // Children live longer than d and may still emit signals, e.g. when a field loses the focus.
    const QList<QObject *> children = findChildren<QObject *>();
    for (QObject *child : children)
        child->disconnect(this);
}

CompilerDefinition CompilerEditor::definition() const
{
    CompilerDefinition result = d->definition;
    if (!result.preset)
        result.grammar = d->grammarJson();
    return result;
}

void CompilerEditor::saveNow()
{
    d->commitEditing();
    if (d->saveTimer.isActive())
        d->save();
}

void CompilerEditor::retranslate()
{
    d->addToken->setText(T("TDIAG.ADDTOKEN"));
    d->addRule->setText(T("TDIAG.ADDRULE"));
    d->undoButton->setToolTip(T("UNDO"));
    d->redoButton->setToolTip(T("REDO"));
    d->generatorChoice->setToolTip(T("TDIAG.GENERATOR"));
    d->openScannerTest->setToolTip(T("TDIAG.TESTSCANNER"));
    d->openTable->setToolTip(T("TDIAG.PARSERTABLE"));
    d->openCompilerTest->setToolTip(T("TDIAG.TESTCOMPILER"));
    d->updateCaptions();
    d->tokens->retranslate();
    d->diagram->retranslate();
    d->scannerTest->retranslate();
    d->compilerTest->retranslate();
    d->parseTable->retranslate();
    d->showCodeTitle();
}

void CompilerEditor::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    d->updateCaptions();
    d->placeHints();
}

} // namespace flaci::gui
