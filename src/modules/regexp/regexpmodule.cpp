// Regular expressions: explanations with examples and a page for experiments.
#include "core/ea.h"
#include "core/grammar.h"
#include "core/i18n.h"
#include "core/regexconvert.h"
#include "core/storage.h"
#include "gui/dialogs.h"
#include "gui/module.h"
#include "gui/richtext.h"
#include "gui/theme.h"
#include "railroad.h"

#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSyntaxHighlighter>
#include <QTabWidget>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <functional>
#include <optional>

namespace flaci::gui {

namespace {

constexpr int ContentWidth = 970;
const QString InputStyle = QStringLiteral("QLineEdit { font-family: @MonoFont; font-size: 17px; }");
constexpr int InputDelay = 500;

/// Syntax tree if the expression is valid and not empty.
std::optional<RegexNode> tryParse(const QString &expression)
{
    if (expression.isEmpty() || !lineMatcher(expression).isValid())
        return std::nullopt;
    try {
        return parseRegex(expression);
    } catch (const Error &) {
        return std::nullopt;
    }
}

QLabel *richLabel(const QString &text = {})
{
    auto *label = new QLabel(text);
    label->setTextFormat(Qt::RichText);
    label->setWordWrap(true);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return label;
}

/// `content` should be empty: Qt calculates its size here, and widgets that are added to their final place are only
/// styled once.
QScrollArea *scrollPage(QWidget *content, QWidget *parent = nullptr)
{
    auto *area = new QScrollArea(parent);
    area->setFrameShape(QFrame::NoFrame);
    area->setWidgetResizable(true);
    area->setWidget(content);
    return area;
}

/// Expression input with the lines of a sample text and the railroad diagram.
class ExampleRow : public QWidget {
public:
    ExampleRow(const QString &storageKey, QWidget *parent) : QWidget(parent), m_storageKey(storageKey)
    {
        auto *layout = new QVBoxLayout(this);
        auto *row = new QHBoxLayout;
        row->setSpacing(24);
        layout->addLayout(row);
        auto *left = new QVBoxLayout;
        m_caption = new QLabel;
        m_caption->setProperty("caption", true);
        m_input = new QLineEdit;
        setThemedStyle(m_input, InputStyle);
        m_error = new QLabel;
        m_error->setProperty("error", true);
        left->addWidget(m_caption);
        left->addWidget(m_input);
        left->addWidget(m_error);
        left->addStretch();
        row->addLayout(left, 1);
        auto *right = new QVBoxLayout;
        m_wordsCaption = new QLabel;
        m_wordsCaption->setProperty("caption", true);
        m_words = new RichText;
        right->addWidget(m_wordsCaption);
        right->addWidget(m_words);
        right->addStretch();
        row->addLayout(right, 1);
        m_diagramCaption = new QLabel;
        m_diagramCaption->setProperty("caption", true);
        layout->addWidget(m_diagramCaption);
        m_diagram = new RailroadDiagram;
        layout->addWidget(m_diagram);

        m_timer.setSingleShot(true);
        m_timer.setInterval(InputDelay);
        connect(m_input, &QLineEdit::textEdited, &m_timer, qOverload<>(&QTimer::start));
        connect(&m_timer, &QTimer::timeout, this, [this] {
            if (!m_storageKey.isEmpty())
                Storage::instance().setValue(m_storageKey, m_input->text());
            apply();
        });
    }

    void setTexts(const QString &expression, const QString &sample)
    {
        m_caption->setText(T("REGEXPEDIT.REGEXP"));
        m_wordsCaption->setText(T("REGEXPEDIT.SEARCHTEXT"));
        m_diagramCaption->setText(T("REGEXPEDIT.RAILROAD.TITLE"));
        m_input->setText(m_storageKey.isEmpty() ? expression : Storage::instance().value(m_storageKey));
        m_sample = sample;
        apply();
    }

private:
    void apply()
    {
        const QString expression = m_input->text();
        const auto tree = tryParse(expression);
        m_error->setText(tree || expression.isEmpty() ? QString() : T("ERRORS.NOREGEXP"));
        const QRegularExpression matcher = lineMatcher(expression);
        QStringList lines;
        for (const QString &line : m_sample.split(QLatin1Char('\n'))) {
            const QString text = line.toHtmlEscaped().replace(QLatin1Char(' '), QStringLiteral("&nbsp;"));
            lines.append(tree && matcher.match(line).hasMatch()
                             ? QStringLiteral("<b style='color:%1'>%2</b>").arg(color::Success().name(), text)
                             : text);
        }
        m_words->setText(lines.join(QStringLiteral("<br>")));
        m_diagramCaption->setVisible(tree.has_value());
        if (tree)
            m_diagram->setExpression(*tree);
        else
            m_diagram->clear();
    }

    QString m_storageKey;
    QString m_sample;
    QLabel *m_caption, *m_error, *m_wordsCaption, *m_diagramCaption;
    RichText *m_words;
    QLineEdit *m_input;
    RailroadDiagram *m_diagram;
    QTimer m_timer;
};

class DefinitionPage : public QWidget {
public:
    /// Fills the page, which should be in its final place. The parts that are not visible at first follow.
    void fill()
    {
        auto *outer = new QHBoxLayout(this);
        auto *column = new QWidget;
        column->setMaximumWidth(ContentWidth);
        outer->addStretch(0);
        outer->addWidget(column, 1);
        outer->addStretch(0);
        auto *layout = new QVBoxLayout(column);
        layout->setSpacing(16);
        layout->setContentsMargins(12, 22, 12, 22);
        layout->addStretch();
        addText(layout, "DEFREGEXP", true);
        addText(layout, "INTRODUCTION", false);
        const char *explanations[] = {"DEFSINGLECHARS", "DEFALTERNATIVE", "DEFOPTIONAL",
                                      "DEFSTAR",        "DEFCLASSES",     "DEFCLASSRANGE"};
        for (int i = 0; i < 6; ++i) {
            addText(layout, explanations[i], true);
            addText(layout, QStringLiteral("EXAMPLES.TEXT%1").arg(i + 1), false);
            addRow(layout, QString(), QStringLiteral("EXAMPLES.EXPRESSION%1").arg(i + 1),
                   QStringLiteral("EXAMPLES.SAMPLETEXT%1").arg(i + 1));
        }
        addText(layout, "DEFSPECIALCHARS", true);
        for (int i = 1; i <= 4; ++i) {
            addText(layout, QStringLiteral("EXAMPLES.TASK%1").arg(i), false);
            addRow(layout, QStringLiteral("RegExpTask%1").arg(i), QString(),
                   QStringLiteral("EXAMPLES.SAMPLETASK%1").arg(i));
        }
        for (int i = 0; i < VisibleParts && !m_parts.isEmpty(); ++i)
            m_parts.takeFirst()();
        connect(&m_timer, &QTimer::timeout, this, [this] {
            if (m_parts.isEmpty())
                m_timer.stop();
            else
                m_parts.takeFirst()();
        });
        if (isVisible())
            m_timer.start(0);
    }

    void retranslate()
    {
        for (const auto &update : std::as_const(m_updates))
            update();
    }

private:
    static QString key(const QString &name) { return QStringLiteral("REGEXPEDIT.") + name; }

    void addText(QVBoxLayout *layout, const QString &name, bool card)
    {
        m_parts.append([this, layout, name, card] {
            auto *label = new RichText(card, layout->parentWidget());
            add(layout, label, [label, name] { label->setText(T(key(name))); });
        });
    }
    void addText(QVBoxLayout *layout, const char *name, bool card) { addText(layout, QString::fromLatin1(name), card); }
    void addRow(QVBoxLayout *layout, const QString &storageKey, const QString &expression, const QString &sample)
    {
        m_parts.append([this, layout, storageKey, expression, sample] {
            auto *row = new ExampleRow(storageKey, layout->parentWidget());
            add(layout, row, [row, expression, sample] {
                row->setTexts(expression.isEmpty() ? QString() : T(key(expression)), T(key(sample)));
            });
        });
    }
    void add(QVBoxLayout *layout, QWidget *widget, const std::function<void()> &update)
    {
        layout->insertWidget(layout->count() - 1, widget); // before the stretch
        update();
        m_updates.append(update);
    }

    // Nothing is created while another page is shown.
    void showEvent(QShowEvent *event) override
    {
        if (!m_parts.isEmpty())
            m_timer.start(0);
        QWidget::showEvent(event);
    }
    void hideEvent(QHideEvent *event) override
    {
        m_timer.stop();
        QWidget::hideEvent(event);
    }

    QTimer m_timer;
    static constexpr int VisibleParts = 7; ///< fill the window in its usual size
    QList<std::function<void()>> m_parts; ///< create the widgets that are still missing
    QList<std::function<void()>> m_updates;
};

/// Shows matching lines in bold green.
class MatchHighlighter : public QSyntaxHighlighter {
public:
    using QSyntaxHighlighter::QSyntaxHighlighter;
    void setExpression(const std::optional<QRegularExpression> &expression)
    {
        m_expression = expression;
        rehighlight();
    }

protected:
    void highlightBlock(const QString &text) override
    {
        if (!m_expression || !m_expression->match(text).hasMatch())
            return;
        QTextCharFormat format;
        format.setForeground(color::Success());
        format.setFontWeight(QFont::Bold);
        setFormat(0, int(text.size()), format);
    }

private:
    std::optional<QRegularExpression> m_expression;
};

class ExperimentPage : public QWidget {
public:
    explicit ExperimentPage(QWidget *parent) : QWidget(parent)
    {
        Storage &storage = Storage::instance();
        auto *outer = new QHBoxLayout(this);
        outer->setContentsMargins(0, 0, 0, 0);
        outer->setSpacing(0);

        auto *content = new QWidget;
        outer->addWidget(scrollPage(content, this), 1);
        auto *layout = new QVBoxLayout(content);
        layout->setContentsMargins(20, 20, 20, 20);
        auto *row = new QHBoxLayout;
        row->setSpacing(24);
        layout->addLayout(row);

        // expressions
        auto *left = new QVBoxLayout;
        row->addLayout(left, 1);
        m_caption = caption(left);
        auto *first = new QHBoxLayout;
        m_input = new QLineEdit(storage.value(QStringLiteral("regExpEditInput")));
        m_input->setObjectName(QStringLiteral("expression"));
        m_switch = iconButton(0xf07d, QString()); // fa-arrows-v
        first->addWidget(m_input);
        first->addWidget(m_switch);
        left->addLayout(first);
        m_error = message(left, QStringLiteral("@Error"));
        m_compare = textButton(QString());
        left->addWidget(m_compare, 0, Qt::AlignLeft);
        m_secondRow = new QWidget;
        auto *second = new QVBoxLayout(m_secondRow);
        second->setContentsMargins(0, 0, 0, 0);
        m_secondCaption = caption(second);
        auto *secondInput = new QHBoxLayout;
        m_second = new QLineEdit(storage.value(QStringLiteral("regExpEditInput2")));
        m_second->setObjectName(QStringLiteral("secondExpression"));
        setThemedStyle(m_input, InputStyle);
        setThemedStyle(m_second, InputStyle);
        m_closeSecond = iconButton(fa::Times, QString());
        secondInput->addWidget(m_second);
        secondInput->addWidget(m_closeSecond);
        second->addLayout(secondInput);
        m_secondError = message(second, QStringLiteral("@Error"));
        m_result = message(second, QStringLiteral("@Success"));
        m_result->setObjectName(QStringLiteral("comparison"));
        left->addWidget(m_secondRow);
        left->addStretch();

        // words
        auto *right = new QVBoxLayout;
        row->addLayout(right, 1);
        auto *wordsHead = new QHBoxLayout;
        m_wordsCaption = new QLabel;
        m_wordsCaption->setProperty("caption", true);
        wordsHead->addWidget(m_wordsCaption, 1);
        m_random = textButton(QString());
        m_random->setObjectName(QStringLiteral("randomWords"));
        wordsHead->addWidget(m_random);
        right->addLayout(wordsHead);
        m_words = new QPlainTextEdit(storage.value(QStringLiteral("regExpEditInputText")));
        m_words->setObjectName(QStringLiteral("words"));
        m_words->setMinimumHeight(140);
        setThemedStyle(m_words, QStringLiteral("font-family: @MonoFont; font-size: 15px;"));
        m_words->setMaximumHeight(240);
        right->addWidget(m_words);
        m_highlighter = new MatchHighlighter(m_words->document());

        m_diagramCaption = caption(layout);
        m_diagram = new RailroadDiagram;
        layout->addWidget(m_diagram);
        auto *buttons = new QHBoxLayout;
        for (QPushButton **button : {&m_toNea, &m_toGrammar, &m_toRegular}) {
            *button = textButton(QString(), true);
            buttons->addWidget(*button);
        }
        buttons->addStretch();
        layout->addSpacing(12);
        layout->addLayout(buttons);
        layout->addStretch();

        m_reference = richLabel();
        m_reference->setAlignment(Qt::AlignTop);
        setThemedStyle(m_reference, QStringLiteral("background: @Surface; padding: 10px;"));
        QScrollArea *sidebar = scrollPage(m_reference);
        sidebar->setFixedWidth(320);
        setThemedStyle(sidebar, QStringLiteral("QScrollArea { background: @Surface; border-left: 1px solid @Border; }"));
        outer->addWidget(sidebar);

        m_timer.setSingleShot(true);
        m_timer.setInterval(InputDelay);
        connect(&m_timer, &QTimer::timeout, this, &ExperimentPage::apply);
        connect(m_input, &QLineEdit::textChanged, &m_timer, qOverload<>(&QTimer::start));
        connect(m_second, &QLineEdit::textChanged, &m_timer, qOverload<>(&QTimer::start));
        connect(m_words, &QPlainTextEdit::textChanged, this, [this] {
            Storage::instance().setValue(QStringLiteral("regExpEditInputText"), m_words->toPlainText());
        });
        connect(m_compare, &QPushButton::clicked, this, [this] { setComparing(true); });
        connect(m_closeSecond, &QToolButton::clicked, this, [this] { setComparing(false); });
        connect(m_switch, &QToolButton::clicked, this, [this] {
            const QString text = m_input->text();
            m_input->setText(m_second->text());
            m_second->setText(text);
            apply();
        });
        connect(m_random, &QPushButton::clicked, this, [this] {
            if (m_tree)
                m_words->setPlainText(randomRegexWords(*m_tree).join(QLatin1Char('\n')) + QLatin1Char('\n'));
        });
        connect(m_toNea, &QPushButton::clicked, this, [this] { convert(&ExperimentPage::saveAsNEA); });
        connect(m_toGrammar, &QPushButton::clicked, this, [this] { convert(&ExperimentPage::saveAsGrammar); });
        connect(m_toRegular, &QPushButton::clicked, this, [this] { convert(&ExperimentPage::saveAsRegularGrammar); });
        setComparing(storage.value(QStringLiteral("RegExpDoCompare")) == QLatin1String("1"));
        retranslate();
    }

    void retranslate()
    {
        m_caption->setText(T("REGEXPEDIT.REGEXPFORL"));
        m_secondCaption->setText(T("REGEXPEDIT.REGEXP2"));
        m_compare->setText(T("REGEXPEDIT.COMPAREREGEXP"));
        m_wordsCaption->setText(T("REGEXPEDIT.SEARCHTEXT"));
        m_random->setText(T("REGEXPEDIT.RANDOMWORDS"));
        m_diagramCaption->setText(T("REGEXPEDIT.RAILROAD.TITLE"));
        m_toNea->setText(T("REGEXPEDIT.SAVEASNEA"));
        m_toGrammar->setText(T("REGEXPEDIT.SAVEASGRAMMAR"));
        m_toRegular->setText(T("REGEXPEDIT.SAVEASREGRAMMAR"));
        static const std::pair<const char *, int> entries[] = {
            {"a", 1},     {"abc", 2},  {"(x|y)", 3},   {"[abc]", 4}, {"[^abc]", 5}, {"[0-9]", 6},
            {"[^0-9]", 7}, {"n+", 8},  {"n*", 9},      {"n{2,4}", 22}, {"n?", 10},  {".", 11},
            {"\\[", 12},  {"\\w", 13}, {"\\W", 14},    {"\\d", 15},  {"\\D", 16},   {"\\s", 17},
            {"\\S", 18},  {"\\n", 19}, {"\\r", 20},    {"\\t", 21}};
        QString html = QStringLiteral("<p style='font-size:17px'><b>%1</b></p><table cellpadding='7'>")
                           .arg(T("REGEXPEDIT.REFERENCE.TITLE"));
        for (const auto &[expression, number] : entries)
            html += QStringLiteral("<tr><td><b>%1</b></td><td>%2</td></tr>")
                        .arg(QString::fromLatin1(expression),
                             T(QStringLiteral("REGEXPEDIT.REFERENCE.R%1").arg(number)));
        m_reference->setText(html + QStringLiteral("</table>"));
        apply();
    }

    void setExpression(const QString &expression)
    {
        m_input->setText(expression);
        apply();
    }

    void saveNow()
    {
        if (m_timer.isActive()) {
            m_timer.stop();
            apply();
        }
    }

private:
    static QLabel *caption(QVBoxLayout *layout)
    {
        auto *label = new QLabel;
        label->setProperty("caption", true);
        layout->addWidget(label);
        return label;
    }
    static QLabel *message(QVBoxLayout *layout, const QString &color)
    {
        auto *label = new QLabel;
        label->setWordWrap(true);
        setThemedStyle(label, QStringLiteral("font-size: 12px; color: %1;").arg(color));
        layout->addWidget(label);
        return label;
    }

    void setComparing(bool comparing)
    {
        m_comparing = comparing;
        Storage::instance().setValue(QStringLiteral("RegExpDoCompare"),
                                     comparing ? QStringLiteral("1") : QStringLiteral("0"));
        m_secondRow->setVisible(comparing);
        m_switch->setVisible(comparing);
        m_compare->setVisible(!comparing);
        apply();
    }

    void apply()
    {
        m_timer.stop();
        const QString expression = m_input->text();
        m_tree = tryParse(expression);
        const bool valid = m_tree.has_value();
        if (valid || expression.isEmpty())
            Storage::instance().setValue(QStringLiteral("regExpEditInput"), expression);
        m_error->setText(valid || expression.isEmpty() ? QString() : T("ERRORS.NOREGEXP"));
        m_highlighter->setExpression(valid ? std::optional(lineMatcher(expression)) : std::nullopt);
        m_diagramCaption->setVisible(valid);
        if (valid)
            m_diagram->setExpression(*m_tree);
        else
            m_diagram->clear();
        for (QPushButton *button : {m_random, m_toNea, m_toGrammar, m_toRegular})
            button->setEnabled(valid);
        if (m_comparing)
            compare();
    }

    void compare()
    {
        const QString second = m_second->text();
        Storage::instance().setValue(QStringLiteral("regExpEditInput2"), second);
        const bool secondValid = tryParse(second).has_value();
        m_secondError->setText(secondValid || second.isEmpty() ? QString() : T("ERRORS.NOREGEXP"));
        m_result->clear();
        if (!m_tree || !secondValid)
            return;
        bool equal = false;
        try {
            equal = areRegexEquivalent(m_input->text(), second);
        } catch (const Error &) {
            // valid for matching, but outside of what can be converted to an automaton
            m_secondError->setText(T("REGEXPEDIT.ISNOTREGULAR"));
            return;
        }
        setThemedStyle(m_result, QStringLiteral("font-size: 12px; color: %1;").arg(equal ? "@Success" : "@Error"));
        m_result->setText(equal ? T("REGEXPEDIT.EQUALREGEXP") : T("REGEXPEDIT.NOTEQUALREGEXP"));
    }

    void convert(void (ExperimentPage::*action)())
    {
        saveNow();
        if (!m_tree)
            return;
        if (!isRegularExpressionRegular(m_input->text())) {
            showMessage(this, T("HINT"), T("REGEXPEDIT.ISNOTREGULAR"));
            return;
        }
        try {
            (this->*action)();
        } catch (const Error &error) {
            showError(this, error.text);
        }
    }

    void saveAsNEA()
    {
        Item item;
        item.name = m_input->text();
        item.setText("Type", QStringLiteral("NEA"));
        item.json = autoLayout(regexToNEA(m_input->text())).toJsonString();
        Navigator::instance().open(ModuleId::Automata, ItemStore::automata().add(item).id);
    }

    void saveGrammar(const QString &text, const QString &testInput)
    {
        const Grammar grammar = parseBNF(text);
        const QJsonObject json{{QStringLiteral("bnf"), grammar.rulesToJson()},
                               {QStringLiteral("lex"), QJsonObject{{QStringLiteral("rules"), grammar.lexToJson()}}},
                               {QStringLiteral("inputText"), text},
                               {QStringLiteral("testInput"), testInput}};
        Item item;
        item.name = m_input->text();
        item.setText("Language", QStringLiteral("L"));
        item.setText("GrammarText", text);
        item.json = QString::fromUtf8(QJsonDocument(json).toJson(QJsonDocument::Compact));
        Navigator::instance().open(ModuleId::Grammars, ItemStore::grammars().add(item).id);
    }
    void saveAsGrammar()
    {
        saveGrammar(regexToGrammar(m_input->text()), m_words->toPlainText().section(QLatin1Char('\n'), 0, 0));
    }
    void saveAsRegularGrammar()
    {
        const LayoutSuspender suspend; // the positions are not needed
        saveGrammar(eaToGrammar(minimalDEA(neaToDea(regexToNEA(m_input->text())))), QString());
    }

    QLabel *m_caption, *m_error, *m_secondCaption, *m_secondError, *m_result, *m_wordsCaption, *m_diagramCaption,
        *m_reference;
    QLineEdit *m_input, *m_second;
    QToolButton *m_switch, *m_closeSecond;
    QPushButton *m_compare, *m_random, *m_toNea, *m_toGrammar, *m_toRegular;
    QWidget *m_secondRow;
    QPlainTextEdit *m_words;
    MatchHighlighter *m_highlighter;
    RailroadDiagram *m_diagram;
    std::optional<RegexNode> m_tree;
    bool m_comparing = false;
    QTimer m_timer;
};

class RegExpModule : public Module {
public:
    explicit RegExpModule(QWidget *parent) : Module(parent)
    {
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        m_tabs = new QTabWidget(this);
        layout->addWidget(m_tabs);
        m_definition = new DefinitionPage;
        m_tabs->addTab(scrollPage(m_definition), QString());
        m_definition->fill();
        m_experimentTab = new QWidget;
        (new QVBoxLayout(m_experimentTab))->setContentsMargins(0, 0, 0, 0);
        m_tabs->addTab(m_experimentTab, QString());
        updateTitles();
        connect(m_tabs, &QTabWidget::currentChanged, this, [this](int index) {
            if (index == 1)
                experiment();
        });
    }
    void retranslate() override
    {
        updateTitles();
        m_definition->retranslate();
        if (m_experiment)
            m_experiment->retranslate();
    }
    /// Other modules pass the expression itself.
    void openItem(const QString &expression) override
    {
        m_tabs->setCurrentIndex(1);
        experiment()->setExpression(expression);
    }
    void saveAll() override
    {
        if (m_experiment)
            m_experiment->saveNow();
    }

private:
    /// Is created when it is needed for the first time.
    ExperimentPage *experiment()
    {
        if (!m_experiment) {
            m_experiment = new ExperimentPage(m_experimentTab);
            m_experimentTab->layout()->addWidget(m_experiment);
        }
        return m_experiment;
    }
    void updateTitles()
    {
        m_tabs->setTabText(0, T("REGEXPEDIT.DEFINITION"));
        m_tabs->setTabText(1, T("REGEXPEDIT.EXPERIMENT"));
    }

    QTabWidget *m_tabs;
    DefinitionPage *m_definition;
    QWidget *m_experimentTab;
    ExperimentPage *m_experiment = nullptr;
};

} // namespace

Module *createRegExpModule(QWidget *parent) { return new RegExpModule(parent); }

} // namespace flaci::gui
