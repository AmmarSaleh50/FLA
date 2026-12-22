#include "diagrameditor.h"
#include "componentpalette.h"
#include "core/account.h"
#include "core/i18n.h"
#include "core/js.h"
#include "diagramcanvas.h"
#include "generator/generator.h"
#include "gui/dialogs.h"
#include "gui/sound.h"
#include "gui/theme.h"
#include "logpanel.h"
#include "modules/vcc/compilereditor.h"
#include "propertypanel.h"
#include "sourcedialog.h"

#include <QApplication>
#include <QClipboard>
#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QShortcut>
#include <QStackedWidget>
#include <QVBoxLayout>

namespace flaci::gui {

using tdiag::Compiler;
using tdiag::Element;
using tdiag::ElementType;

namespace {

constexpr int SaveDelay = 2000;
constexpr int SideBarWidth = 320;
constexpr int ToolBarHeight = 48;
constexpr char16_t EditGlyph = 0xf044;
constexpr char16_t FolderGlyph = 0xf115;
constexpr char16_t TrashGlyph = 0xf014;

const char *ToolBarStyle = R"(
#toolBar { background: rgb(2,119,189); }
#toolBar QLabel { color: white; font-size: 12px; font-weight: 500; padding-left: 10px; }
#toolBar QPushButton { color: white; padding: 8px 10px; }
#toolBar QPushButton:hover { background: rgba(255,255,255,0.15); }
#toolBar QPushButton:disabled { color: rgba(0,0,0,0.35); }
)";

/// Runs an action that writes to the storage and shows its error.
template <typename Action> void reportErrors(QWidget *parent, const Action &action)
{
    try {
        action();
    } catch (const Error &error) {
        showError(parent, error.text);
    }
}

} // namespace

DiagramEditor::DiagramEditor(const Item &item, const ItemStore &store, QWidget *parent)
    : DocumentEditor(item, store, parent), m_diagram(m_library), m_runner(m_diagram)
{
    m_diagram.load(item.json.isEmpty() ? QStringLiteral("[]") : item.json);
    m_savedState = m_diagram.currentState();
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(SaveDelay);
    connect(&m_saveTimer, &QTimer::timeout, this, [this] { reportErrors(this, [this] { save(); }); });

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    m_pages = new QStackedWidget;
    layout->addWidget(m_pages);
    m_diagramPage = new QWidget;
    m_pages->addWidget(m_diagramPage);
    auto *column = new QVBoxLayout(m_diagramPage);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(0);
    column->addWidget(createToolBar());
    auto *row = new QHBoxLayout;
    row->setSpacing(0);
    column->addLayout(row, 1);
    row->addWidget(createSideBar());

    m_canvas = new DiagramCanvas(m_diagram);
    m_canvas->setFocusPolicy(Qt::ClickFocus);
    setFocusProxy(m_canvas);
    m_scroll = new QScrollArea;
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setWidget(m_canvas);
    m_scroll->viewport()->installEventFilter(this);
    row->addWidget(m_scroll, 1);
    m_log = new LogPanel;
    m_log->hide();
    row->addWidget(m_log);
    m_dragFrame = new QFrame(this);
    m_dragFrame->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_dragFrame->setStyleSheet(
        QStringLiteral("border: 2px dashed #eee; background: rgba(0,0,255,51);"));
    m_dragFrame->hide();

    connect(m_canvas, &DiagramCanvas::selectionChanged, this, [this] {
        m_properties->flush();
        if (const Element *element = m_diagram.find(selectedElement());
            element && element->type == ElementType::Compiler)
            reportErrors(this, [&] { m_diagram.updateCompiler(element->id); });
        refresh();
    });
    connect(m_canvas, &DiagramCanvas::elementsMoved, this, [this] {
        m_diagram.addUndoStep();
        refresh();
    });
    connect(m_palette, &ComponentPalette::dragMoved, this, &DiagramEditor::dragComponent);
    connect(m_palette, &ComponentPalette::dragFinished, this, &DiagramEditor::dropComponent);
    m_properties->setDiagram(item.guid());
    m_properties->edited = [this](int id, PropertyPanel::Field field, const QString &value) {
        Element *element = m_diagram.find(id);
        if (!element)
            return;
        element->*field = value;
        reportErrors(this, [&] { m_diagram.updateCompiler(id); });
        m_diagram.refresh();
        m_diagram.addUndoStep();
        refresh();
    };
    connect(m_log, &LogPanel::closeRequested, m_log, &QWidget::hide);
    connect(m_log, &LogPanel::resizeRequested, this, &DiagramEditor::updateLogWidth);
    connect(&m_runner, &tdiag::DiagramRunner::logChanged, this, [this] { m_log->setLog(m_runner.log()); });
    connect(&m_runner, &tdiag::DiagramRunner::stepFinished, this, [this](const QList<int> &elements) {
        m_canvas->highlight(elements);
        refresh();
    });

    connect(&m_runner, &tdiag::DiagramRunner::alertRequested, this,
            [this](const QString &text) { showMessage(this, T("HINT"), text.toHtmlEscaped()); }, Qt::QueuedConnection);

    connect(&m_runner, &tdiag::DiagramRunner::soundRequested, this, [this](const QByteArray &wav) {
        m_hasSound = true;
        playSound(wav);
    });

    connect(&m_runner, &tdiag::DiagramRunner::copyRequested, this,
            [](const QString &text) { QApplication::clipboard()->setText(text); });
    connect(&m_runner, &tdiag::DiagramRunner::fileRequested, this,
            [this](const QString &name, const QByteArray &data) { saveFile(this, fileNameFor(name), QString(), data); },
            Qt::QueuedConnection);

    const auto addShortcut = [this](const QKeySequence &keys, void (DiagramEditor::*action)()) {
        connect(new QShortcut(keys, m_diagramPage, nullptr, nullptr, Qt::WidgetWithChildrenShortcut),
                &QShortcut::activated, this, action);
    };
    addShortcut(QKeySequence::Undo, &DiagramEditor::undo);
    addShortcut(QKeySequence::Redo, &DiagramEditor::redo);
    addShortcut(QKeySequence::Delete, &DiagramEditor::removeSelected);
    DiagramEditor::retranslate();
    refresh();
}

QPushButton *DiagramEditor::addToolButton(QLayout *layout, char16_t glyph, const char *text, const char *name,
                                          void (DiagramEditor::*action)())
{
    auto *button = new QPushButton;
    button->setObjectName(QString::fromLatin1(name));
    button->setIcon(icon(glyph, Qt::white));
    button->setIconSize({16, 16});
    button->setCursor(Qt::PointingHandCursor);
    connect(button, &QPushButton::clicked, this, action);
    layout->addWidget(button);
    m_buttons.append({button, text});
    return button;
}

QWidget *DiagramEditor::createToolBar()
{
    auto *bar = new QWidget;
    bar->setObjectName(QStringLiteral("toolBar"));
    bar->setAttribute(Qt::WA_StyledBackground);
    bar->setStyleSheet(QString::fromLatin1(ToolBarStyle));
    bar->setFixedHeight(ToolBarHeight);
    auto *row = new QHBoxLayout(bar);
    row->setContentsMargins(0, 0, 10, 0);
    row->setSpacing(2);
    m_componentsTitle = new QLabel;
    m_componentsTitle->setFixedWidth(SideBarWidth);
    row->addWidget(m_componentsTitle);
    m_elementTitle = new QLabel;
    row->addWidget(m_elementTitle);
    m_editButton = addToolButton(row, EditGlyph, "TDIAG.EDITELEMENT", "edit", &DiagramEditor::editSelected);
    m_selectButton =
        addToolButton(row, FolderGlyph, "TDIAG.SELECTELEMENT", "select", &DiagramEditor::selectSource);
    m_copyButton = addToolButton(row, fa::Copy, "TDIAG.COPYELEMENTS", "copy", &DiagramEditor::copySelected);
    m_deleteButton =
        addToolButton(row, TrashGlyph, "TDIAG.DELETEELEMENTS", "delete", &DiagramEditor::removeSelected);
    row->addSpacing(28);
    m_undoButton = addToolButton(row, fa::Undo, "UNDO", "undo", &DiagramEditor::undo);
    m_redoButton = addToolButton(row, fa::Repeat, "REDO", "redo", &DiagramEditor::redo);
    row->addStretch();
    m_runButton = addToolButton(row, fa::Play, "TDIAG.RUN", "run", &DiagramEditor::run);
    return bar;
}

QWidget *DiagramEditor::createSideBar()
{
    auto *bar = new QWidget;
    bar->setObjectName(QStringLiteral("sideBar"));
    bar->setAttribute(Qt::WA_StyledBackground);
    bar->setStyleSheet(QStringLiteral("#sideBar { background: white; border-right: 1px solid #ccc; }"
                                      "#selectedTitle { background: rgb(2,119,189); color: white;"
                                      " font-size: 12px; font-weight: 500; padding-left: 10px; }"));
    bar->setFixedWidth(SideBarWidth);
    auto *column = new QVBoxLayout(bar);
    column->setContentsMargins(0, 0, 1, 0);
    column->setSpacing(0);
    m_palette = new ComponentPalette;
    column->addWidget(m_palette);
    m_selectedTitle = new QLabel;
    m_selectedTitle->setObjectName(QStringLiteral("selectedTitle"));
    m_selectedTitle->setFixedHeight(ToolBarHeight);
    column->addWidget(m_selectedTitle);
    m_properties = new PropertyPanel;
    column->addWidget(m_properties);
    column->addStretch(1);
    return bar;
}

// --- state ---------------------------------------------------------------------------------------

int DiagramEditor::selectedElement() const
{
    return m_diagram.selection().size() == 1 ? m_diagram.selection().constFirst() : 0;
}

void DiagramEditor::refresh()
{
    m_canvas->refresh();
    updateControls();
    if (m_diagram.toJson() != m_savedState)
        m_saveTimer.start();
}

void DiagramEditor::updateControls()
{
    const Element *element = m_diagram.find(selectedElement());
    m_properties->setElement(element);
    m_selectedTitle->setVisible(element);
    m_editButton->setEnabled(element && element->type != ElementType::Comment && !element->isPreset());
    m_selectButton->setEnabled(element && element->isTranslator() && !element->dockedBottomLeft);
    m_copyButton->setEnabled(!m_diagram.selection().isEmpty());
    m_deleteButton->setEnabled(!m_diagram.selection().isEmpty());
    m_undoButton->setEnabled(m_diagram.canUndo());
    m_redoButton->setEnabled(m_diagram.canRedo());
    const bool runnable = element
        ? element->dockedBottom
            || (element->isExecutable()
                && (element->isPreset() || !element->code.isEmpty() || !element->fromURL.isEmpty()))
        : !m_diagram.selection().isEmpty();
    m_runButton->setEnabled(runnable);
}

void DiagramEditor::save()
{
    m_properties->flush();
    if (m_compilerEditor)
        m_compilerEditor->saveNow();
    m_saveTimer.stop();
    const QString state = m_diagram.toJson();
    if (state == m_savedState)
        return;
    m_item.json = state;
    store();
    m_savedState = state;
}

void DiagramEditor::activated()
{
    m_log->updateButtons();
    updateLogWidth();
    m_canvas->refresh();
}

void DiagramEditor::retranslate()
{
    m_componentsTitle->setText(T("TDIAG.COMPONENTS"));
    m_elementTitle->setText(T("TDIAG.ELEMENT"));
    m_selectedTitle->setText(T("TDIAG.SELECTEDELEMENT"));
    for (const auto &[button, key] : std::as_const(m_buttons)) {
        const bool iconOnly = button == m_undoButton || button == m_redoButton;
        button->setText(iconOnly ? QString() : QLatin1Char(' ') + T(key));
        button->setToolTip(iconOnly ? T(key) : QString());
    }
    m_palette->retranslate();
    m_properties->retranslate();
    m_log->retranslate();
    if (m_compilerEditor)
        m_compilerEditor->retranslate();
    updateControls();
}

void DiagramEditor::updateLogWidth() { m_log->setFixedWidth(width() * LogPanel::widthPercentage() / 100); }

void DiagramEditor::resizeEvent(QResizeEvent *event)
{
    DocumentEditor::resizeEvent(event);
    updateLogWidth();
}

bool DiagramEditor::eventFilter(QObject *object, QEvent *event)
{
    if (object == m_scroll->viewport() && event->type() == QEvent::Resize)
        m_canvas->setViewportSize(m_scroll->viewport()->size());
    return DocumentEditor::eventFilter(object, event);
}

// --- actions -------------------------------------------------------------------------------------

void DiagramEditor::editSelected()
{
    m_properties->flush();
    const Element *element = m_diagram.find(selectedElement());
    if (!element)
        return;
    if (element->isTranslator() && element->written == QLatin1String("TDL"))
        openCompiler(element->id);
    else
        editCode(element->id);
}

void DiagramEditor::selectSource()
{
    m_properties->flush();
    const int id = selectedElement();
    const Element *element = m_diagram.find(id);
    if (!element)
        return;
    if (!element->isTranslator()) {
        editCode(id);
        return;
    }
    if (const auto choice = askSource(this, m_diagram, *element)) {
        reportErrors(this, [&] { m_diagram.chooseSource(id, *choice); });
        refresh();
    }
}

void DiagramEditor::editCode(int id)
{
    const Element element = *m_diagram.find(id);
    const std::optional<QString> code = askCode(this, element);
    if (!code)
        return;
    if (Element *target = m_diagram.find(id))
        target->code = *code;
    m_diagram.refresh();
    m_diagram.addUndoStep();
    refresh();
}

void DiagramEditor::copySelected()
{
    m_properties->flush();
    reportErrors(this, [this] { m_diagram.copySelected(); });
    refresh();
}

void DiagramEditor::removeSelected()
{
    if (m_diagram.selection().isEmpty())
        return;
    m_diagram.removeSelected();
    refresh();
}

void DiagramEditor::undo()
{
    m_properties->flush();
    m_diagram.undo();
    refresh();
}

void DiagramEditor::redo()
{
    m_diagram.redo();
    refresh();
}

DiagramEditor::~DiagramEditor()
{
    if (m_hasSound)
        playSound({});
}

void DiagramEditor::run()
{
    if (m_hasSound)
        playSound({});
    m_hasSound = false;
    m_properties->flush();
    m_log->show();
    updateLogWidth();
    m_runner.run(tdiag::runnableElements(m_diagram, m_diagram.selection()));
}

// --- compiler editor -----------------------------------------------------------------------------

void DiagramEditor::openCompiler(int id)
{
    std::optional<Compiler> compiler;
    reportErrors(this, [&] { compiler = m_diagram.openCompiler(id); });
    refresh();
    if (!compiler)
        return;
    closeCompiler();
    CompilerDefinition definition;
    definition.id = compiler->id;
    definition.name = compiler->name;
    definition.inputLanguage = compiler->inputLanguage;
    definition.outputLanguage = compiler->outputLanguage;
    if (!compiler->generator.isEmpty())
        definition.generator = compiler->generator;
    definition.lastInput = compiler->lastInput;
    definition.grammar = QJsonDocument::fromJson(compiler->json.toUtf8()).object();
    definition.preset = compiler->preset;
    m_openCompiler = compiler->id;
    m_compilerEditor = new CompilerEditor(definition);
    connect(m_compilerEditor, &CompilerEditor::changed, this, &DiagramEditor::storeCompiler);
    connect(m_compilerEditor, &CompilerEditor::closeRequested, this, &DiagramEditor::closeCompiler);
    m_pages->addWidget(m_compilerEditor);
    m_pages->setCurrentWidget(m_compilerEditor);
    m_compilerEditor->setFocus();
}

void DiagramEditor::storeCompiler()
{
    std::optional<Compiler> compiler = m_library.find(m_openCompiler);
    if (!compiler || compiler->preset || !m_compilerEditor)
        return;
    const CompilerDefinition definition = m_compilerEditor->definition();
    compiler->lastInput = definition.lastInput;
    compiler->generator = definition.generator;
    m_diagram.setGenerator(compiler->id, definition.generator);
    compiler->json = QString::fromUtf8(QJsonDocument(definition.grammar).toJson(QJsonDocument::Compact));
    if (Account::exists()) { // the server offers the generated parser under the address of the compiler
        try {
            compiler->code = definition.generator == QLatin1String("LL1")
                ? generator::generateLL1(definition.grammar)
                : generator::generateLALR(definition.grammar).code;
        } catch (const Error &) {
            // the last working version stays available while the definition contains errors
        }
    }
    reportErrors(this, [&] { m_library.update(*compiler); });
}

void DiagramEditor::closeCompiler()
{
    if (!m_compilerEditor)
        return;
    m_compilerEditor->saveNow();
    m_pages->setCurrentWidget(m_diagramPage);
    m_pages->removeWidget(m_compilerEditor);
    m_compilerEditor->deleteLater();
    m_compilerEditor = nullptr;
    m_openCompiler.clear();
    refresh();
}

// --- new elements --------------------------------------------------------------------------------

void DiagramEditor::dragComponent(ElementType type, const QPoint &topLeft, const QSize &size)
{
    const QWidget *view = m_scroll->viewport();
    const QPoint position = view->mapFromGlobal(topLeft);
    const QPoint scrolled(-m_canvas->x(), -m_canvas->y());
    const double x = DiagramCanvas::snapped(position.x()) + scrolled.x();
    const double y = DiagramCanvas::snapped(position.y()) + scrolled.y();
    m_dragFrame->setGeometry(QRect(mapFromGlobal(topLeft), size));
    m_dragFrame->show();
    m_dragFrame->raise();
    if (!view->rect().adjusted(-tdiag::GridSize, -tdiag::GridSize, 1, 1).contains(position))
        m_diagram.cancelNewElement();
    else if (m_diagram.newElement())
        m_diagram.moveNewElement(x, y);
    else
        m_diagram.beginNewElement(type, x, y);
    refresh();
}

void DiagramEditor::dropComponent()
{
    m_dragFrame->hide();
    const Element *element = m_diagram.find(m_diagram.newElement());
    m_diagram.endNewElement();
    if (!element)
        return;
    const bool receivesContent =
        element->type == ElementType::Io ? element->dockedLeft : element->dockedBottomLeft;
    const bool needsSource = element->type != ElementType::Comment && !receivesContent;
    m_diagram.addUndoStep();
    refresh();
    if (needsSource)
        selectSource();
}

} // namespace flaci::gui
