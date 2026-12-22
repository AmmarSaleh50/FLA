#include "simulationpanel.h"
#include "core/i18n.h"
#include "gui/theme.h"
#include "uitools.h"
#include "wordview.h"

#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace flaci::automata {

namespace {

using namespace flaci::gui;

constexpr int KeyColumns = 4;
constexpr int MaxKeyboardHeight = 220;
const QString CaptionStyle = QStringLiteral("font-size: 12px; color: rgba(0,0,0,0.54);");

QLabel *caption(const QString &text)
{
    auto *label = new QLabel(text);
    label->setStyleSheet(CaptionStyle);
    return label;
}

QToolButton *smallButton(char16_t glyph, const QColor &colour, const QString &toolTip = {})
{
    QToolButton *button = iconButton(glyph, toolTip);
    button->setIcon(icon(glyph, colour));
    button->setIconSize({14, 14});
    button->setFocusPolicy(Qt::NoFocus);
    return button;
}

QPushButton *controlButton(char16_t glyph, const QString &text, const QString &toolTip = {})
{
    QPushButton *button = textButton(text, true);
    button->setIcon(icon(glyph, Qt::white));
    button->setToolTip(toolTip);
    button->setFocusPolicy(Qt::NoFocus);
    return button;
}

} // namespace

SimulationPanel::SimulationPanel(AutomatonDocument *document, SimulationPlayer *player, QWidget *parent)
    : QScrollArea(parent), m_document(document), m_player(player)
{
    setFrameShape(QFrame::NoFrame);
    setWidgetResizable(true);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setStyleSheet(QStringLiteral("QScrollArea, #simulationContent { background: white; }"));
    auto *content = new QWidget;
    content->setObjectName(QStringLiteral("simulationContent"));
    m_layout = new QVBoxLayout(content);
    m_layout->setContentsMargins(16, 12, 16, 12);
    m_layout->setSpacing(10);
    m_layout->addWidget(createInputRow());
    m_keyboard = new QScrollArea;
    m_keyboard->setFrameShape(QFrame::NoFrame);
    m_keyboard->setWidgetResizable(true);
    m_keyboard->hide();
    m_layout->addWidget(m_keyboard);
    m_layout->addWidget(createControls());
    m_layout->addWidget(createSpeedSlider());
    m_layout->addStretch();
    setWidget(content);

    connect(document, &AutomatonDocument::changed, this, [this](AutomatonDocument::Change change) {
        if (change == AutomatonDocument::Change::Position)
            return;
        refreshInput();
        refreshLastInputs();
        if (change != AutomatonDocument::Change::Input)
            refreshKeyboard();
    });
    connect(player, &SimulationPlayer::updated, this, &SimulationPanel::refreshControls);
    refreshInput();
    refreshKeyboard();
    refreshControls();
    refreshLastInputs();
}

QWidget *SimulationPanel::createInputRow()
{
    auto *widget = new QWidget;
    auto *layout = new QVBoxLayout(widget);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(2);
    auto *head = new QHBoxLayout;
    head->addWidget(caption(T("AUTOEDIT.INPUTWORD")), 1);
    if (m_document->type() != AutomatonType::MEALY && m_document->type() != AutomatonType::MOORE) {
        QToolButton *random = smallButton(fa::Magic, color::Stroke, T("AUTOEDIT.RANDOMINPUTWORD"));
        random->setObjectName(QStringLiteral("randomInput"));
        connect(random, &QToolButton::clicked, this, &SimulationPanel::randomRequested);
        head->addWidget(random);
    }
    layout->addLayout(head);

    auto *row = new QHBoxLayout;
    m_word = new WordView;
    m_word->setObjectName(QStringLiteral("inputWord"));
    connect(m_word, &WordView::clicked, this, [this](int index) { // a click removes the symbol
        QStringList input = m_document->automaton().simulationInput;
        if (index < 0 || index >= input.size())
            return;
        input.removeAt(index);
        setInput(input);
    });
    row->addWidget(m_word, 1);
    QToolButton *add = smallButton(fa::Plus, color::Primary);
    add->setObjectName(QStringLiteral("openKeyboard"));
    connect(add, &QToolButton::clicked, this, [this] {
        m_keyboard->show();
        refreshInput();
        window()->setFocus(); // typed characters go to the input, see AutomatonEditor::keyPressEvent
        setFocus();
    });
    m_addButton = add;
    QToolButton *clear = smallButton(fa::Trash, color::Primary);
    connect(clear, &QToolButton::clicked, this, [this] { setInput({}); });
    m_clearButton = clear;
    row->addWidget(add, 0, Qt::AlignBottom);
    row->addWidget(clear, 0, Qt::AlignBottom);
    layout->addLayout(row);
    auto *line = new QFrame;
    line->setFixedHeight(1);
    line->setStyleSheet(QStringLiteral("background: rgba(0,0,0,0.12);"));
    layout->addWidget(line);
    return widget;
}

QWidget *SimulationPanel::createControls()
{
    auto *widget = new QWidget;
    auto *row = new QHBoxLayout(widget);
    row->setContentsMargins(0, 0, 0, 0);
    m_start = controlButton(fa::Play, T("AUTOEDIT.STARTSIMULATION"));
    m_start->setObjectName(QStringLiteral("startSimulation"));
    m_pause = controlButton(fa::Pause, T("AUTOEDIT.PAUSESIMULATION"));
    m_resume = controlButton(fa::Play, T("AUTOEDIT.CONTINUESIMULATION"));
    m_next = controlButton(fa::StepForward, QString(), T("AUTOEDIT.NEXTSTEPSIMULATION"));
    m_restart = controlButton(fa::Undo, QString(), T("AUTOEDIT.RESTARTSIMULATION"));
    row->addWidget(m_start, 1);
    row->addWidget(m_pause, 1);
    row->addWidget(m_resume, 1);
    row->addWidget(m_next);
    row->addWidget(m_restart);
    connect(m_start, &QPushButton::clicked, this, &SimulationPanel::startRequested);
    connect(m_restart, &QPushButton::clicked, this, &SimulationPanel::restartRequested);
    connect(m_pause, &QPushButton::clicked, m_player, &SimulationPlayer::pause);
    connect(m_resume, &QPushButton::clicked, m_player, &SimulationPlayer::resume);
    connect(m_next, &QPushButton::clicked, m_player, &SimulationPlayer::next);
    return widget;
}

QWidget *SimulationPanel::createSpeedSlider()
{
    auto *widget = new QWidget;
    auto *grid = new QGridLayout(widget);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->addWidget(caption(T("AUTOEDIT.SLOW")), 0, 0);
    grid->addWidget(caption(T("AUTOEDIT.FAST")), 0, 1, Qt::AlignRight);
    auto *slider = new QSlider(Qt::Horizontal);
    slider->setRange(0, SimulationPlayer::MaxSpeed);
    slider->setValue(m_player->speed());
    slider->setMinimumHeight(22);
    slider->setFocusPolicy(Qt::NoFocus);
    connect(slider, &QSlider::valueChanged, m_player, &SimulationPlayer::setSpeed);
    grid->addWidget(slider, 1, 0, 1, 2);
    return widget;
}

void SimulationPanel::setInput(const QStringList &input)
{
    m_player->stop();
    m_document->setInput(input);
}

void SimulationPanel::closeKeyboard()
{
    if (!isKeyboardOpen())
        return;
    m_keyboard->hide();
    refreshInput();
    m_document->rememberInput();
}

void SimulationPanel::refreshInput()
{
    m_word->setWord(m_document->automaton().simulationInput);
    m_addButton->setVisible(!isKeyboardOpen());
    m_clearButton->setVisible(isKeyboardOpen());
}

void SimulationPanel::refreshKeyboard()
{
    auto *keys = new QWidget;
    auto *grid = new QGridLayout(keys);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(6);
    const QStringList &alphabet = m_document->automaton().alphabet;
    for (int i = 0; i < alphabet.size(); ++i) {
        const QString symbol = alphabet[i];
        QPushButton *key = textButton(buttonText(symbol), true);
        key->setObjectName(QStringLiteral("key_") + symbol);
        key->setFocusPolicy(Qt::NoFocus);
        connect(key, &QPushButton::clicked, this,
                [this, symbol] { setInput(m_document->automaton().simulationInput + QStringList{symbol}); });
        grid->addWidget(key, i / KeyColumns, i % KeyColumns);
    }
    m_keyboard->setWidget(keys); // deletes the previous keys
    m_keyboard->setFixedHeight(std::min(MaxKeyboardHeight, keys->sizeHint().height() + 4));
}

void SimulationPanel::refreshControls()
{
    const bool running = m_player->isRunning();
    const bool paused = m_player->isPaused() && !running;
    m_start->setVisible(!running && !paused);
    m_pause->setVisible(running);
    m_resume->setVisible(paused);
    m_next->setVisible(paused);
    m_restart->setVisible(paused);
}

void SimulationPanel::refreshLastInputs()
{
    if (m_lastInputs) { // may contain the button that caused the change
        m_layout->removeWidget(m_lastInputs);
        m_lastInputs->hide();
        m_lastInputs->deleteLater();
    }
    m_lastInputs = new QWidget;
    auto *layout = new QVBoxLayout(m_lastInputs);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    const QColor grey(0x99, 0x99, 0x99);
    const Automaton &automaton = m_document->automaton();

    auto *head = new QHBoxLayout;
    head->setSpacing(4);
    QToolButton *checkAll = smallButton(fa::Question, grey);
    checkAll->setObjectName(QStringLiteral("checkAllInputs"));
    connect(checkAll, &QToolButton::clicked, this,
            [this] { emit checkRequested(m_document->automaton().lastInputs); });
    head->addWidget(checkAll);
    head->addWidget(caption(T("AUTOEDIT.LASTINPUTS")), 1);
    layout->addLayout(head);

    for (int i = 0; i < automaton.lastInputs.size(); ++i) {
        const QStringList input = automaton.lastInputs[i];
        const int accepted = automaton.acceptCache.value(acceptKey(input));
        auto *row = new QHBoxLayout;
        row->setSpacing(4);
        QToolButton *status = accepted > 0 ? smallButton(fa::Check, QColor(0, 128, 0))
            : accepted < 0                 ? smallButton(fa::Times, Qt::red)
                                           : smallButton(fa::Question, grey);
        connect(status, &QToolButton::clicked, this, [this, input] { emit checkRequested({input}); });
        auto *word = new WordView;
        word->setWord(input);
        connect(word, &WordView::clicked, this, [this, input] { setInput(input); });
        QToolButton *remove = smallButton(fa::Trash, color::Primary);
        connect(remove, &QToolButton::clicked, this, [this, i] { m_document->removeLastInput(i); });
        row->addWidget(status, 0, Qt::AlignTop);
        row->addWidget(word, 1, Qt::AlignVCenter);
        row->addWidget(remove, 0, Qt::AlignTop);
        layout->addLayout(row);
    }
    m_layout->insertWidget(m_layout->count() - 1, m_lastInputs); // in front of the stretch
}

} // namespace flaci::automata
