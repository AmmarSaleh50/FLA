#include "popups.h"
#include "core/i18n.h"
#include "gui/theme.h"
#include "uitools.h"

#include <QCheckBox>
#include <QComboBox>
#include <QGraphicsDropShadowEffect>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <functional>
#include <limits>
#include <ranges>

namespace flaci::automata {

namespace {

using namespace flaci::gui;

constexpr int TypingDelay = 500;
constexpr int MaxListHeight = 350;
constexpr int SymbolColumns = 4;
const QString Epsilon = QStringLiteral("ε");

QLabel *caption(const QString &text)
{
    auto *label = new QLabel(text);
    setThemedStyle(label, QStringLiteral("font-size: 12px; color: @Caption;"));
    return label;
}

/// A field with its caption above.
QVBoxLayout *field(const QString &text, QWidget *widget)
{
    auto *layout = new QVBoxLayout;
    layout->setSpacing(2);
    layout->addWidget(caption(text));
    layout->addWidget(widget);
    return layout;
}

QPushButton *actionButton(char16_t glyph, const QString &text)
{
    QPushButton *button = textButton(text);
    button->setIcon(icon(glyph, color::Primary));
    button->setStyleSheet(QStringLiteral("text-align: left;"));
    return button;
}

/// Choice between symbols; `values` may contain "" for epsilon.
QComboBox *symbolBox(const QStringList &values, const QString &current, bool firstIsBold = false)
{
    auto *box = new QComboBox;
    for (const QString &value : values)
        box->addItem(value.isEmpty() ? Epsilon : value, value);
    if (firstIsBold && box->count() > 0) {
        QFont bold = box->font();
        bold.setBold(true);
        box->setItemData(0, bold, Qt::FontRole);
    }
    box->setCurrentIndex(box->findData(current));
    box->setMinimumWidth(64);
    return box;
}

/// Free text with a menu of the known output symbols.
QWidget *outputField(QLineEdit *edit, const QStringList &symbols, const std::function<void(const QString &)> &choose)
{
    auto *widget = new QWidget;
    auto *row = new QHBoxLayout(widget);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(0);
    row->addWidget(edit);
    constexpr char16_t CaretDown = 0xf0d7;
    QToolButton *button = iconButton(CaretDown, QString());
    button->setPopupMode(QToolButton::InstantPopup);
    auto *menu = new QMenu(button);
    for (const QString &symbol : symbols)
        menu->addAction(buttonText(symbol), button, [choose, symbol] { choose(symbol); });
    button->setMenu(menu);
    row->addWidget(button);
    return widget;
}

} // namespace

Popup::Popup(AutomatonDocument *document, QWidget *parent) : QFrame(parent), m_document(document)
{
    setObjectName(QStringLiteral("popup"));
    setThemedStyle(this, QStringLiteral("#popup { background: @SurfaceRaised; border: 1px solid @BorderStrong; border-radius: 12px; }"));
    auto *shadow = new QGraphicsDropShadowEffect(this);
    shadow->setBlurRadius(24);
    shadow->setOffset(0, 6);
    shadow->setColor(QColor(0, 0, 0, 90));
    setGraphicsEffect(shadow);
    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(12, 12, 12, 8);
    m_layout->setSizeConstraint(QLayout::SetFixedSize);
}

void Popup::openAt(const QPoint &position)
{
    move(position);
    show();
    fitIntoParent();
    raise();
}

void Popup::fitIntoParent()
{
    constexpr int Distance = 32;
    m_layout->activate();
    adjustSize();
    const QSize space = parentWidget()->size() - size() - QSize(Distance, Distance);
    move(std::max(0, std::min(x(), space.width())), std::max(0, std::min(y(), space.height())));
}

// --- StatePopup -------------------------------------------------------------------------------------

StatePopup::StatePopup(AutomatonDocument *document, int state, QWidget *parent)
    : Popup(document, parent), m_state(state), m_typing(new QTimer(this))
{
    const AutomatonType type = document->type();
    m_name = new QLineEdit;
    m_name->setObjectName(QStringLiteral("stateName"));
    m_name->setMinimumWidth(180);
    m_layout->addLayout(field(T("AUTOEDIT.STATENAME"), m_name));
    if (type == AutomatonType::MOORE) {
        m_output = new QLineEdit;
        m_output->setObjectName(QStringLiteral("stateOutput"));
        m_layout->addLayout(field(T("AUTOEDIT.OUTPUT") + QStringLiteral(" (λ: Q → ∆)"),
                                  outputField(m_output, document->automaton().stackAlphabet,
                                              [this](const QString &symbol) {
                                                  m_document->setOutput(m_state, symbol);
                                              })));
    }
    if (type != AutomatonType::MEALY && type != AutomatonType::MOORE) {
        m_final = new QCheckBox(T("AUTOEDIT.FINALSTATE"));
        m_layout->addWidget(m_final);
        connect(m_final, &QCheckBox::clicked, this, [this](bool on) { m_document->setFinal(m_state, on); });
    }
    m_start = new QCheckBox(T("AUTOEDIT.STARTSTATE"));
    m_layout->addWidget(m_start);
    connect(m_start, &QCheckBox::clicked, this, [this](bool on) { m_document->setStart(m_state, on); });
    QPushButton *remove = actionButton(fa::Trash, T("AUTOEDIT.DELETESTATE"));
    m_layout->addWidget(remove);
    connect(remove, &QPushButton::clicked, this, [this] {
        m_typing->stop();
        m_document->removeState(m_state);
    });

    m_typing->setSingleShot(true);
    m_typing->setInterval(TypingDelay);
    connect(m_typing, &QTimer::timeout, this, &StatePopup::apply);
    for (QLineEdit *edit : {m_name, m_output}) {
        if (!edit)
            continue;
        connect(edit, &QLineEdit::textEdited, m_typing, qOverload<>(&QTimer::start));
        connect(edit, &QLineEdit::returnPressed, this, &StatePopup::apply);
    }
    connect(document, &AutomatonDocument::changed, this, &StatePopup::refresh);
    refresh();
}

void StatePopup::applyPending()
{
    if (m_typing->isActive())
        apply();
}

void StatePopup::apply()
{
    m_typing->stop();
    const QString output = m_output ? m_output->text() : QString(); // renaming refreshes the fields
    m_document->renameState(m_state, m_name->text());
    const State *state = m_document->automaton().stateById(m_state);
    if (m_output && state && state->output != output)
        m_document->setOutput(m_state, output);
}

void StatePopup::refresh()
{
    const State *state = m_document->automaton().stateById(m_state);
    if (!state || m_typing->isActive())
        return;
    if (m_name->text() != state->name)
        m_name->setText(state->name);
    if (m_output && m_output->text() != state->output)
        m_output->setText(state->output);
    if (m_final)
        m_final->setChecked(state->final);
    m_start->setChecked(state->start);
}

// --- TransitionPopup --------------------------------------------------------------------------------

TransitionPopup::TransitionPopup(AutomatonDocument *document, const TransitionRef &transition, QWidget *parent)
    : Popup(document, parent), m_transition(transition),
      m_target(findTransition(document->automaton(), transition)->target)
{
    rebuild();
}

void TransitionPopup::scheduleRebuild()
{
    // the widget that caused the change is still in use
    QTimer::singleShot(0, this, [this] {
        rebuild();
        fitIntoParent();
    });
}

void TransitionPopup::rebuild()
{
    const Transition *transition = findTransition(m_document->automaton(), m_transition);
    if (m_content) {
        if (auto *area = m_content->findChild<QScrollArea *>())
            m_scrollPosition = area->verticalScrollBar()->value();
        m_layout->removeWidget(m_content);
        m_content->hide();
        m_content->deleteLater();
        m_content = nullptr;
    }
    if (!transition)
        return;

    const bool plain = m_document->type() == AutomatonType::MOORE || isFinite(m_document->type());
    m_content = new QWidget;
    auto *layout = new QVBoxLayout(m_content);
    layout->setContentsMargins(0, 0, 0, 0);

    QWidget *list;
    if (plain) {
        list = createSymbolButtons(*transition);
    } else {
        list = new QWidget;
        auto *rows = new QVBoxLayout(list);
        rows->setContentsMargins(0, 0, 8, 0);
        for (const auto [i, label] : std::views::enumerate(transition->labels))
            rows->addWidget(createLabelRow(i, label));
    }
    auto *area = new QScrollArea;
    area->setFrameShape(QFrame::NoFrame);
    area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    area->setWidgetResizable(true);
    list->setObjectName(QStringLiteral("labels"));
    setThemedStyle(area, QStringLiteral("QScrollArea, #labels { background: @SurfaceRaised; }"));
    area->setWidget(list);
    const QSize size = list->sizeHint();
    area->setFixedSize(size.width() + (size.height() > MaxListHeight ? 12 : 0), std::min(size.height(), MaxListHeight));
    layout->addWidget(area);

    auto *line = new QFrame;
    line->setFixedHeight(1);
    setThemedStyle(line, QStringLiteral("background: @Divider;"));
    layout->addWidget(line);
    if (plain && m_document->automaton().alphabet.size() > 3) {
        auto *row = new QHBoxLayout;
        constexpr char16_t PlusSquare = 0xf196;
        constexpr char16_t MinusSquare = 0xf147;
        for (const bool on : {true, false}) {
            QPushButton *button = actionButton(on ? PlusSquare : MinusSquare,
                                               on ? T("AUTOEDIT.SELECTALL") : T("AUTOEDIT.SELECTNONE"));
            connect(button, &QPushButton::clicked, this, [this, on] {
                m_document->setAllSymbols(m_transition, on);
                scheduleRebuild();
            });
            row->addWidget(button);
        }
        layout->addLayout(row);
    }
    if (!plain) {
        QPushButton *add = actionButton(fa::Plus, T("AUTOEDIT.ADDLABEL"));
        connect(add, &QPushButton::clicked, this, [this] {
            m_document->addDefaultLabel(m_transition);
            m_scrollPosition = std::numeric_limits<int>::max();
            scheduleRebuild();
        });
        layout->addWidget(add);
    }
    QPushButton *remove = actionButton(fa::Trash, T("AUTOEDIT.DELETETRANSITION"));
    remove->setObjectName(QStringLiteral("deleteTransition"));
    connect(remove, &QPushButton::clicked, this, [this] { m_document->removeTransition(m_transition); });
    layout->addWidget(remove);
    m_layout->addWidget(m_content);
    m_content->show();
    QTimer::singleShot(0, area, [this, area] { area->verticalScrollBar()->setValue(m_scrollPosition); });
}

QWidget *TransitionPopup::createSymbolButtons(const Transition &transition)
{
    auto *widget = new QWidget;
    auto *grid = new QGridLayout(widget);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(6);
    QStringList symbols = m_document->automaton().alphabet;
    if (m_document->type() == AutomatonType::NEA)
        symbols.append(QString());
    for (const auto [i, symbol] : std::views::enumerate(std::as_const(symbols))) {
        QPushButton *button = textButton(symbol.isEmpty() ? Epsilon : buttonText(symbol), transition.hasPlain(symbol));
        button->setObjectName(QStringLiteral("symbol_") + symbol);
        button->setMinimumWidth(60);
        if (!transition.hasPlain(symbol))
            setThemedStyle(button, QStringLiteral("background: @SurfaceDim; color: @Text;"));
        connect(button, &QPushButton::clicked, this, [this, symbol] {
            m_document->toggleSymbol(m_transition, symbol);
            scheduleRebuild();
        });
        grid->addWidget(button, i / SymbolColumns, i % SymbolColumns);
    }
    return widget;
}

QWidget *TransitionPopup::createLabelRow(int index, const Label &label)
{
    const Automaton &automaton = m_document->automaton();
    auto *widget = new QWidget;
    auto *row = new QHBoxLayout(widget);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(10);

    // changes one part of the label
    const auto modify = [this, index](auto change) {
        const Transition *transition = findTransition(m_document->automaton(), m_transition);
        if (!transition || index >= transition->labels.size())
            return;
        Label changed = transition->labels[index];
        change(changed);
        m_document->setLabel(m_transition, index, changed);
    };
    const auto addBox = [&](const QString &text, QComboBox *box, QString Label::*member) {
        connect(box, &QComboBox::activated, this, [modify, box, member] {
            modify([&](Label &changed) { changed.*member = box->currentData().toString(); });
        });
        row->addLayout(field(text, box), 1);
    };

    switch (label.shape) {
    case Label::Stack: {
        addBox(T("AUTOEDIT.TOPOFSTACK"), symbolBox(automaton.stackAlphabet, label.top, true), &Label::top);
        addBox(T("AUTOEDIT.INPUTCHAR"), symbolBox(automaton.alphabet + QStringList{QString()}, label.read),
               &Label::read);
        auto *word = new QWidget;
        auto *symbols = new QHBoxLayout(word);
        symbols->setContentsMargins(0, 0, 0, 0);
        symbols->setSpacing(0);
        if (label.push.isEmpty())
            symbols->addWidget(new QLabel(Epsilon));
        for (const auto [i, symbol] : std::views::enumerate(label.push)) { // a click removes the symbol
            auto *button = new QToolButton;
            button->setText(buttonText(symbol));
            button->setStyleSheet(QStringLiteral("padding: 2px 3px;"));
            connect(button, &QToolButton::clicked, this, [this, modify, i] {
                modify([i](Label &changed) { changed.push.removeAt(i); });
                scheduleRebuild();
            });
            symbols->addWidget(button);
        }
        QToolButton *add = iconButton(fa::Plus, QString());
        add->setIcon(icon(fa::Plus, color::Primary));
        add->setIconSize({14, 14});
        add->setPopupMode(QToolButton::InstantPopup);
        auto *menu = new QMenu(add);
        for (const QString &symbol : automaton.stackAlphabet) {
            menu->addAction(buttonText(symbol), this, [this, modify, symbol] {
                modify([&symbol](Label &changed) { changed.push.append(symbol); });
                scheduleRebuild();
            });
        }
        add->setMenu(menu);
        symbols->addWidget(add);
        symbols->addStretch();
        word->setMinimumWidth(110);
        row->addLayout(field(T("AUTOEDIT.STACKWORD"), word), 1);
        break;
    }
    case Label::Tape: {
        addBox(T("AUTOEDIT.READ"), symbolBox(automaton.stackAlphabet, label.read), &Label::read);
        addBox(T("AUTOEDIT.WRITE"), symbolBox(automaton.stackAlphabet, label.write), &Label::write);
        auto *direction = new QComboBox;
        direction->addItem(T("AUTOEDIT.RIGHT"), QStringLiteral("R"));
        direction->addItem(T("AUTOEDIT.LEFT"), QStringLiteral("L"));
        direction->addItem(T("AUTOEDIT.NONE"), QStringLiteral("N"));
        direction->setCurrentIndex(direction->findData(label.move));
        addBox(T("AUTOEDIT.DIRECTION"), direction, &Label::move);
        break;
    }
    case Label::Mealy: {
        addBox(T("AUTOEDIT.INPUT"), symbolBox(automaton.alphabet, label.read), &Label::read);
        auto *output = new QLineEdit(label.write);
        output->setMinimumWidth(100);
        const auto apply = [modify, output] {
            modify([&](Label &changed) { changed.write = output->text(); });
        };
        auto *typing = new QTimer(output);
        typing->setSingleShot(true);
        typing->setInterval(TypingDelay);
        connect(output, &QLineEdit::textEdited, typing, qOverload<>(&QTimer::start));
        connect(typing, &QTimer::timeout, this, apply);
        connect(output, &QLineEdit::editingFinished, this, apply);
        row->addLayout(field(T("AUTOEDIT.OUTPUT"),
                             outputField(output, automaton.stackAlphabet,
                                         [output, apply](const QString &symbol) {
                                             output->setText(symbol);
                                             apply();
                                         })),
                       2);
        break;
    }
    case Label::Plain: break;
    }

    QToolButton *remove = iconButton(fa::Trash, T("AUTOEDIT.DELETELABEL"));
    remove->setIcon(icon(fa::Trash, color::Primary));
    connect(remove, &QToolButton::clicked, this, [this, index] {
        m_document->removeLabel(m_transition, index);
        scheduleRebuild();
    });
    row->addWidget(remove, 0, Qt::AlignBottom);
    return widget;
}

} // namespace flaci::automata
