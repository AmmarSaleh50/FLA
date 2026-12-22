#include "sidepanel.h"
#include "core/i18n.h"
#include "gui/theme.h"

#include <QCheckBox>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QRadioButton>
#include <QTimer>
#include <QVBoxLayout>

namespace flaci::automata {

namespace {

using namespace flaci::gui;

constexpr int TypingDelay = 1000;

QVBoxLayout *prepare(QScrollArea *area)
{
    area->setFrameShape(QFrame::NoFrame);
    area->setWidgetResizable(true);
    area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setThemedStyle(area, QStringLiteral("QScrollArea, #sideContent { background: @Surface; }"));
    auto *content = new QWidget;
    content->setObjectName(QStringLiteral("sideContent"));
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(10);
    area->setWidget(content);
    return layout;
}

QLabel *addIconText(QVBoxLayout *layout, char16_t glyph, const ThemeColor &colour, QWidget *row)
{
    auto *box = new QHBoxLayout(row);
    box->setContentsMargins(0, 0, 0, 0);
    box->setSpacing(10);
    auto *symbol = new QLabel;
    const auto draw = [symbol, glyph, colour] { symbol->setPixmap(icon(glyph, colour).pixmap(18, 18)); };
    draw();
    QObject::connect(&ThemeNotifier::instance(), &ThemeNotifier::changed, symbol, draw);
    box->addWidget(symbol, 0, Qt::AlignTop);
    auto *text = new QLabel;
    text->setWordWrap(true);
    text->setTextInteractionFlags(Qt::TextSelectableByMouse);
    box->addWidget(text, 1);
    layout->addWidget(row);
    return text;
}

/// Rich text that behaves like the text of a radio button.
class RadioLabel : public QLabel {
public:
    explicit RadioLabel(QRadioButton *button) : m_button(button) { setWordWrap(true); }

protected:
    void mouseReleaseEvent(QMouseEvent *event) override
    {
        if (rect().contains(event->position().toPoint()))
            m_button->click();
    }

private:
    QRadioButton *m_button;
};

} // namespace

DefinitionPanel::DefinitionPanel(AutomatonDocument *document, QWidget *parent) : QScrollArea(parent)
{
    QVBoxLayout *layout = prepare(this);
    m_descriptionRow = new QWidget;
    m_description = addIconText(layout, fa::Comment, color::PrimaryDark, m_descriptionRow);
    m_description->setTextFormat(Qt::PlainText);
    setThemedStyle(m_description, QStringLiteral("color: @PrimaryDark;"));
    const QString type = typeName(document->type());
    addIconText(layout, fa::Info, color::Stroke, new QWidget)->setText(T(QStringLiteral("AUTOEDIT.DEF") + type));

    const bool mealy = document->type() == AutomatonType::MEALY;
    if (mealy || document->type() == AutomatonType::DEA || document->type() == AutomatonType::MOORE) {
        m_allowPartial = new QCheckBox(mealy ? T("AUTOEDIT.ALLOWPARTIAL2") : T("AUTOEDIT.ALLOWPARTIAL"));
        m_allowPartial->setObjectName(QStringLiteral("allowPartial"));
        layout->addWidget(m_allowPartial);
        const auto refresh = [this, document] { m_allowPartial->setChecked(document->automaton().allowPartial); };
        refresh();
        connect(document, &AutomatonDocument::changed, this, refresh);
        connect(m_allowPartial, &QCheckBox::clicked, this, [this, document](bool on) {
            document->setAllowPartial(on);
            emit allowPartialChanged();
        });
    }
    layout->addStretch();
}

void DefinitionPanel::setDescription(const QString &text)
{
    m_description->setText(text);
    m_descriptionRow->setVisible(!text.isEmpty());
}

/// One alphabet: four presets and a free one.
class AlphabetPanel::Section : public QWidget {
public:
    Section(AutomatonDocument *document, bool isInput) : m_document(document), m_isInput(isInput)
    {
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 12);
        layout->setSpacing(8);
        const AutomatonType type = document->type();
        const bool isOutput = !isPushdown(type) && type != AutomatonType::TM;
        const QString title = isInput ? T("AUTOEDIT.INPUTALPHABET")
            : isOutput                ? T("AUTOEDIT.OUTPUTALPHABET")
            : isPushdown(type)        ? T("AUTOEDIT.STACKALPHABET")
                                      : T("AUTOEDIT.TAPEALPHABET");
        layout->addWidget(new QLabel(QStringLiteral("<b>%1</b>").arg(title)));

        m_symbol = isInput ? QStringLiteral("Σ") : isOutput ? QStringLiteral("∆") : QStringLiteral("Γ");
        m_boldFirst = !isInput && !isOutput;
        for (int i = 0; i <= Presets; ++i) {
            auto *row = new QHBoxLayout;
            auto *radio = new QRadioButton;
            radio->setObjectName(QStringLiteral("%1Alphabet%2").arg(isInput ? QStringLiteral("input")
                                                                            : QStringLiteral("stack")).arg(i));
            auto *label = new RadioLabel(radio);
            row->addWidget(radio, 0, Qt::AlignTop);
            row->addWidget(label, 1);
            layout->addLayout(row);
            m_radios.append(radio);
            m_labels.append(label);
            QObject::connect(radio, &QRadioButton::clicked, this, [this, i] { choose(i); });
        }
        for (int i = 0; i < Presets; ++i)
            m_labels[i]->setText(description(i, presets()[i]));

        m_customField = new QWidget;
        auto *custom = new QVBoxLayout(m_customField);
        custom->setContentsMargins(0, 0, 0, 0);
        auto *caption = new QLabel(T("AUTOEDIT.ALHABETCHARS"));
        setThemedStyle(caption, QStringLiteral("font-size: 12px; color: @Caption;"));
        custom->addWidget(caption);
        m_edit = new QLineEdit;
        m_edit->setObjectName(isInput ? QStringLiteral("inputAlphabetEdit") : QStringLiteral("stackAlphabetEdit"));
        custom->addWidget(m_edit);
        layout->addWidget(m_customField);
        if (m_boldFirst) {
            m_initial = new QLabel;
            layout->addWidget(m_initial);
        }

        m_typing = new QTimer(this);
        m_typing->setSingleShot(true);
        m_typing->setInterval(TypingDelay);
        QObject::connect(m_edit, &QLineEdit::textEdited, m_typing, qOverload<>(&QTimer::start));
        QObject::connect(m_edit, &QLineEdit::editingFinished, this, [this] { applyPending(); });
        QObject::connect(m_typing, &QTimer::timeout, this, [this] { apply(); });
        QObject::connect(document, &AutomatonDocument::changed, this, [this](AutomatonDocument::Change change) {
            if (change == AutomatonDocument::Change::Replaced)
                m_custom = false;
            if (change == AutomatonDocument::Change::Replaced || change == AutomatonDocument::Change::Content)
                refresh();
        });
        refresh();
    }

    void applyPending()
    {
        if (m_typing->isActive())
            apply();
    }

private:
    static constexpr int Presets = 4;

    const QList<QStringList> &presets() const { return m_isInput ? inputAlphabets() : stackAlphabets(); }
    const QStringList &current() const
    {
        return m_isInput ? m_document->automaton().alphabet : m_document->automaton().stackAlphabet;
    }

    QString description(int index, QStringList symbols) const
    {
        for (QString &symbol : symbols)
            symbol = symbol.toHtmlEscaped();
        if (m_boldFirst && !symbols.isEmpty())
            symbols[0] = QStringLiteral("<b>%1</b>").arg(symbols[0]);
        if (m_isInput && index == 1)
            symbols = {symbols[0], symbols[1], symbols[2], QStringLiteral("..."), symbols.last()};
        return QStringLiteral("%1<sub>%2</sub> = { %3 }")
            .arg(m_symbol, QString::number(index + 1), symbols.join(QStringLiteral(", ")));
    }

    void set(const QStringList &alphabet)
    {
        if (m_isInput)
            m_document->setAlphabet(alphabet);
        else
            m_document->setStackAlphabet(alphabet);
    }

    void choose(int index)
    {
        m_typing->stop();
        m_custom = index == Presets;
        if (m_custom)
            refresh();
        else
            set(presets()[index]);
    }

    void apply()
    {
        m_typing->stop();
        m_custom = true;
        const QStringList alphabet = AutomatonDocument::parseAlphabet(m_edit->text());
        if (alphabet != current())
            set(alphabet);
    }

    void refresh()
    {
        const int preset = m_custom ? -1 : int(presets().indexOf(current()));
        const int selected = preset < 0 ? Presets : preset;
        m_radios[selected]->setChecked(true);
        m_customField->setVisible(selected == Presets);
        if (selected == Presets)
            m_customSymbols = current();
        m_labels[Presets]->setText(m_customSymbols.isEmpty()
                                       ? QStringLiteral("%1<sub>5</sub> %2").arg(m_symbol, T("AUTOEDIT.CREATEALPHABET"))
                                       : description(Presets, m_customSymbols));
        if (!m_edit->hasFocus() && !m_typing->isActive())
            m_edit->setText(current().join(QLatin1Char(',')));
        if (m_initial) {
            const QString title = m_document->type() == AutomatonType::TM ? T("AUTOEDIT.INITIALTAPECHAR")
                                                                          : T("AUTOEDIT.INITIALSTACKCHAR");
            m_initial->setText(QStringLiteral("<b>%1: %2</b>")
                                   .arg(title, current().value(0, QStringLiteral("?")).toHtmlEscaped()));
        }
    }

    AutomatonDocument *m_document;
    bool m_isInput;
    bool m_boldFirst = false; ///< the first symbol is the initial one
    bool m_custom = false;    ///< the free alphabet was chosen although it equals a preset
    QString m_symbol;
    QStringList m_customSymbols;
    QList<QRadioButton *> m_radios;
    QList<QLabel *> m_labels;
    QWidget *m_customField;
    QLineEdit *m_edit;
    QLabel *m_initial = nullptr;
    QTimer *m_typing;
};

AlphabetPanel::AlphabetPanel(AutomatonDocument *document, QWidget *parent) : QScrollArea(parent)
{
    QVBoxLayout *layout = prepare(this);
    m_sections.append(new Section(document, true));
    if (!isFinite(document->type()))
        m_sections.append(new Section(document, false));
    for (Section *section : std::as_const(m_sections))
        layout->addWidget(section);
    layout->addStretch();
}

void AlphabetPanel::applyPending()
{
    for (Section *section : std::as_const(m_sections))
        section->applyPending();
}

} // namespace flaci::automata
