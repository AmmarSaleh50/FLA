// Introduction to alphabets, words, word sets and languages.
#include "core/i18n.h"
#include "core/storage.h"
#include "gui/module.h"
#include "gui/theme.h"
#include "tokenflow.h"
#include "words.h"

#include <QButtonGroup>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QTabWidget>
#include <QVBoxLayout>

namespace flaci::gui {

namespace {

constexpr int ContentWidth = 970;
constexpr int WordStep = 5;
constexpr int LanguageStep = 10;
constexpr int UserAlphabet = 5;

const QList<QStringList> &presets()
{
    static const QList<QStringList> alphabets = [] {
        QStringList letters, digits;
        for (char c = 'a'; c <= 'z'; ++c)
            letters.append(QString(QLatin1Char(c)));
        for (char c = '0'; c <= '9'; ++c)
            digits.append(QString(QLatin1Char(c)));
        // book, cloud, eye, flask, heart, star
        const QStringList icons{QStringLiteral("icon:f02d"), QStringLiteral("icon:f0c2"), QStringLiteral("icon:f06e"),
                                QStringLiteral("icon:f0c3"), QStringLiteral("icon:f004"), QStringLiteral("icon:f005")};
        const QStringList keywords{QStringLiteral("begin"),  QStringLiteral("end"),    QStringLiteral("for"),
                                   QStringLiteral("while"),  QStringLiteral("do"),     QStringLiteral("repeat"),
                                   QStringLiteral("until")};
        return QList<QStringList>{{QStringLiteral("0"), QStringLiteral("1")}, letters, digits, icons, keywords};
    }();
    return alphabets;
}

/// Quoted word, optionally followed by a comma.
QList<Token> wordTokens(const Word &word, bool comma)
{
    QList<Token> tokens{{QStringLiteral("\""), Token::Text}};
    for (const QString &character : word)
        tokens.append({character, Token::Chip});
    tokens.append({comma ? QStringLiteral("\",") : QStringLiteral("\""), Token::Text});
    return tokens;
}

/// Scrollable column with explanations.
class Page : public QScrollArea {
public:
    Page()
    {
        setFrameShape(QFrame::NoFrame);
        setWidgetResizable(true);
        auto *content = new QWidget;
        auto *outer = new QHBoxLayout(content);
        auto *column = new QWidget;
        column->setMaximumWidth(ContentWidth);
        outer->addWidget(column, 1);
        outer->addStretch(0);
        body = new QVBoxLayout(column);
        body->setSpacing(16);
        setWidget(content);
    }
    QLabel *addText(bool card)
    {
        auto *label = new QLabel;
        label->setTextFormat(Qt::RichText);
        label->setWordWrap(true);
        if (card)
            label->setStyleSheet(QStringLiteral("background: white; padding: 16px 20px; border: 1px solid #ddd;"));
        body->addWidget(label);
        return label;
    }
    QVBoxLayout *body;
};

class LanguagesModule : public Module {
public:
    explicit LanguagesModule(QWidget *parent) : Module(parent)
    {
        for (const QJsonValue &value :
             QJsonDocument::fromJson(Storage::instance().value(QStringLiteral("userAlphabet")).toUtf8()).array())
            m_userAlphabet.append(value.toString());
        m_selected = m_userAlphabet.isEmpty() ? 0 : UserAlphabet;
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        m_tabs = new QTabWidget;
        m_tabs->setObjectName(QStringLiteral("languageTabs"));
        layout->addWidget(m_tabs);
        createAlphabetPage();
        createWordPage();
        createWordSetPage();
        createLanguagePage();
        setAlphabet();
        LanguagesModule::retranslate();
    }

    void retranslate() override
    {
        m_tabs->setTabText(0, T("LANGUAGES.ALPHABETANDCHARACTERS"));
        m_tabs->setTabText(1, T("LANGUAGES.WORD"));
        m_tabs->setTabText(2, T("LANGUAGES.WORDSET"));
        m_tabs->setTabText(3, T("LANGUAGES.LANGUAGE"));
        for (const auto &[label, key] : std::as_const(m_labels))
            label->setText(T(key));
        for (const auto &[button, key] : std::as_const(m_buttons))
            button->setText(T(key));
        updateAlphabetChoices();
        updateWord();
        updateWordSet();
        updateLanguage();
        updateFilters();
    }

private:
    // --- construction ---
    void addText(Page *page, const char *key, bool card)
    {
        m_labels.append({page->addText(card), QString::fromLatin1(key)});
    }
    QPushButton *addButton(QBoxLayout *layout, const char *key, bool raised, const std::function<void()> &clicked)
    {
        QPushButton *button = textButton(QString(), raised);
        connect(button, &QPushButton::clicked, this, clicked);
        layout->addWidget(button, 0, Qt::AlignLeft);
        m_buttons.append({button, QString::fromLatin1(key)});
        return button;
    }
    QPushButton *addNext(Page *page, const char *key)
    {
        QPushButton *button =
            addButton(page->body, key, true, [this] { m_tabs->setCurrentIndex(m_tabs->currentIndex() + 1); });
        page->body->addStretch();
        return button;
    }
    static TokenFlow *addFlow(QBoxLayout *layout, const char *name)
    {
        auto *flow = new TokenFlow;
        flow->setObjectName(QString::fromLatin1(name));
        layout->addWidget(flow);
        return flow;
    }
    /// Radio button followed by a flow describing the choice.
    static TokenFlow *addChoice(QVBoxLayout *layout, QButtonGroup *group, int id)
    {
        auto *row = new QHBoxLayout;
        auto *radio = new QRadioButton;
        group->addButton(radio, id);
        auto *flow = new TokenFlow;
        row->addWidget(radio, 0, Qt::AlignTop);
        row->addWidget(flow, 1);
        radio->setFixedHeight(32);
        layout->addLayout(row);
        return flow;
    }

    void createAlphabetPage()
    {
        auto *page = new Page;
        addText(page, "LANGUAGES.DEFALPHABET", true);
        addText(page, "LANGUAGES.SELECTALPHABET", false);
        m_alphabetGroup = new QButtonGroup(this);
        for (int i = 0; i <= UserAlphabet; ++i)
            m_alphabetFlows.append(addChoice(page->body, m_alphabetGroup, i));
        m_alphabetGroup->button(m_selected)->setChecked(true);
        m_userCaption = new QLabel;
        m_userCaption->setStyleSheet(QStringLiteral("font-size: 12px; color: rgba(0,0,0,0.54); margin-left: 35px;"));
        m_labels.append({m_userCaption, QStringLiteral("LANGUAGES.ALHABETCHARS")});
        page->body->addWidget(m_userCaption);
        m_userInput = new QLineEdit(m_userAlphabet.join(QStringLiteral(", ")));
        m_userInput->setObjectName(QStringLiteral("userAlphabet"));
        m_userInput->setFixedWidth(340);
        auto *row = new QHBoxLayout;
        row->addSpacing(35);
        row->addWidget(m_userInput);
        row->addStretch();
        page->body->addLayout(row);
        m_toWord = addNext(page, "LANGUAGES.NEXTTOWORD");
        m_tabs->addTab(page, QString());

        connect(m_alphabetGroup, &QButtonGroup::idClicked, this, [this](int id) {
            m_selected = id;
            setAlphabet();
        });
        connect(m_userInput, &QLineEdit::textEdited, this, [this](const QString &text) {
            m_userAlphabet.clear();
            for (const QString &part : text.split(QLatin1Char(',')))
                if (const QString character = part.trimmed(); !character.isEmpty() && !m_userAlphabet.contains(character))
                    m_userAlphabet.append(character);
            Storage::instance().setValue(
                QStringLiteral("userAlphabet"),
                QString::fromUtf8(QJsonDocument(QJsonArray::fromStringList(m_userAlphabet)).toJson(QJsonDocument::Compact)));
            setAlphabet();
        });
    }

    void createWordPage()
    {
        auto *page = new Page;
        addText(page, "LANGUAGES.DEFWORD", true);
        addText(page, "LANGUAGES.BUILDWORDHINT", false);
        m_wordAlphabet = addFlow(page->body, "wordAlphabet");
        m_wordFlow = addFlow(page->body, "word");
        addText(page, "LANGUAGES.DELETECHARSHINT", false);
        addText(page, "LANGUAGES.DEFWORDLENGTH", true);
        m_lengthFlow = addFlow(page->body, "wordLength");
        addNext(page, "LANGUAGES.NEXTTOWORDLENGTH");
        m_tabs->addTab(page, QString());
    }

    void createWordSetPage()
    {
        auto *page = new Page;
        addText(page, "LANGUAGES.DEFWORDSET", true);
        m_setAlphabet = addFlow(page->body, "setAlphabet");
        m_setFlow = addFlow(page->body, "wordSet");
        addButton(page->body, "LANGUAGES.SHOWMOREITEMS", false, [this] { showMoreWords(); });
        addNext(page, "LANGUAGES.NEXTTOLANGUAGE");
        m_tabs->addTab(page, QString());
    }

    void createLanguagePage()
    {
        auto *page = new Page;
        addText(page, "LANGUAGES.DEFLANGUAGE", true);
        m_languageAlphabet = addFlow(page->body, "languageAlphabet");
        addText(page, "LANGUAGES.BUILDLANGUAGEHINT", false);
        auto *row = new QHBoxLayout;
        row->setSpacing(24);
        auto *left = new QVBoxLayout;
        m_sourceFlow = addFlow(left, "languageSource");
        addButton(left, "LANGUAGES.SHOWMOREITEMS", false, [this] { showMoreWords(); });
        left->addStretch();
        auto *right = new QVBoxLayout;
        m_languageFlow = addFlow(right, "language");
        m_languageMore = addButton(right, "LANGUAGES.SHOWMOREITEMS", false, [this] {
            // continues after the last word; an empty set starts with the words of length 1
            m_language += wordsAfter(m_alphabet, m_language.isEmpty() ? Word() : m_language.constLast(), WordStep);
            updateLanguage();
        });
        right->addStretch();
        row->addLayout(left, 1);
        row->addLayout(right, 1);
        page->body->addLayout(row);

        addText(page, "LANGUAGES.DEFLANGUAGELIMITS", true);
        addText(page, "LANGUAGES.ALTERNATIVEHINT", false);
        m_filterGroup = new QButtonGroup(this);
        for (int i = 1; i <= 4; ++i)
            m_filterFlows.append(addChoice(page->body, m_filterGroup, i));
        connect(m_filterGroup, &QButtonGroup::idClicked, this, [this] { resetFilterWords(); });
        m_filterFlow = addFlow(page->body, "filteredLanguage");
        m_filterMore = addButton(page->body, "LANGUAGES.SHOWMOREITEMS", false, [this] {
            m_filterCount += LanguageStep;
            updateFilterWords();
        });
        page->body->addStretch();
        m_tabs->addTab(page, QString());
    }

    // --- state changes ---
    void setAlphabet()
    {
        const bool user = m_selected == UserAlphabet;
        m_userCaption->setVisible(user);
        m_userInput->setVisible(user);
        const bool usable = !user || !m_userAlphabet.isEmpty();
        m_toWord->setEnabled(usable);
        for (int i = 1; i < m_tabs->count(); ++i)
            m_tabs->setTabEnabled(i, usable);
        const QStringList alphabet = user ? m_userAlphabet : presets()[m_selected];
        updateAlphabetChoices();
        if (alphabet == m_alphabet)
            return;
        m_alphabet = alphabet;
        m_word.clear();
        m_wordSetCount = WordStep;
        m_language.clear();
        m_languageHasDots = false;
        m_filterStart = m_alphabet.value(1, m_alphabet.value(0));
        m_filterFirst = m_alphabet.value(0);
        m_filterSecond = m_alphabet.value(1, m_alphabet.value(0));
        m_filterLength = 3;
        m_filterPart = m_alphabet.size() > 2 ? m_alphabet.mid(0, 3) : m_alphabet.mid(0, 1);
        m_filterGroup->setExclusive(false);
        for (QAbstractButton *button : m_filterGroup->buttons())
            button->setChecked(false);
        m_filterGroup->setExclusive(true);
        updateWord();
        updateWordSet();
        updateLanguage();
        updateFilters();
    }

    void showMoreWords()
    {
        m_wordSetCount += WordStep;
        updateWordSet();
    }

    void addToLanguage(const Word &word)
    {
        if (m_language.contains(word))
            return;
        const auto position = std::upper_bound(m_language.begin(), m_language.end(), word,
                                               [this](const Word &a, const Word &b) { return wordLess(m_alphabet, a, b); });
        m_language.insert(position, word);
        updateLanguage();
    }

    void resetFilterWords()
    {
        m_filterCount = LanguageStep;
        updateFilters();
    }

    // --- views ---
    static void addAlphabet(TokenFlow *flow, const QList<Token> &name, const QStringList &alphabet,
                            const std::function<void(const QString &)> &clicked = {})
    {
        flow->add(name);
        flow->add({{QStringLiteral("= {"), Token::Text}});
        for (qsizetype i = 0; i < alphabet.size(); ++i) {
            QList<Token> tokens{{alphabet[i], Token::Chip}};
            if (i + 1 < alphabet.size())
                tokens.append({QStringLiteral(" ,"), Token::Text});
            const QString character = alphabet[i];
            flow->add(tokens, clicked ? [clicked, character](int token) { if (token == 0) clicked(character); }
                                      : std::function<void(int)>());
        }
        flow->add({{QStringLiteral("}"), Token::Text}});
    }

    void showAlphabet(TokenFlow *flow, const std::function<void(const QString &)> &clicked = {}) const
    {
        flow->clear();
        flow->add({{T("ALPHABET"), Token::Text}});
        addAlphabet(flow, {{QStringLiteral("A"), Token::Italic}}, m_alphabet, clicked);
    }

    void updateAlphabetChoices()
    {
        for (int i = 0; i <= UserAlphabet; ++i) {
            TokenFlow *flow = m_alphabetFlows[i];
            flow->clear();
            const QList<Token> name{{QStringLiteral("A"), Token::Text}, {QString::number(i + 1), Token::Subscript}};
            const auto select = [this, i](int) {
                m_alphabetGroup->button(i)->click();
            };
            if (i == UserAlphabet && m_userAlphabet.isEmpty()) {
                flow->add(name, select);
                flow->add({{T("LANGUAGES.CREATESELF"), Token::Text}}, select);
            } else if (i == 1) {
                flow->add(name, select);
                flow->add({{QStringLiteral("= { a, b, c, ..., z }"), Token::Text}}, select);
            } else {
                addAlphabet(flow, name, i == UserAlphabet ? m_userAlphabet : presets()[i],
                            [select](const QString &) { select(0); });
            }
        }
    }

    void updateWord()
    {
        showAlphabet(m_wordAlphabet, [this](const QString &character) {
            m_word.append(character);
            updateWord();
        });
        m_wordFlow->clear();
        m_wordFlow->add({{T("LANGUAGES.WORD"), Token::Text}});
        m_wordFlow->add({{QStringLiteral("w"), Token::Italic}});
        m_wordFlow->add({{QStringLiteral("="), Token::Text}});
        m_wordFlow->add(wordTokens(m_word, false), [this](int token) {
            if (token >= 1 && token <= m_word.size()) {
                m_word.removeAt(token - 1);
                updateWord();
            }
        });
        m_lengthFlow->clear();
        m_lengthFlow->add({{T("LANGUAGES.WORDLENGTH"), Token::Text}});
        m_lengthFlow->add({{QStringLiteral("|"), Token::Text}, {QStringLiteral("w"), Token::Italic},
                           {QStringLiteral("| ="), Token::Text}});
        m_lengthFlow->add({{QString::number(m_word.size()), Token::Bold}});
    }

    void updateWordSet()
    {
        showAlphabet(m_setAlphabet);
        showAlphabet(m_languageAlphabet);
        QList<Word> words{Word()};
        if (!m_alphabet.isEmpty())
            words += wordsAfter(m_alphabet, Word(), m_wordSetCount);
        for (TokenFlow *flow : {m_setFlow, m_sourceFlow}) {
            const bool source = flow == m_sourceFlow;
            flow->clear();
            flow->add({{QStringLiteral("A"), Token::Italic}, {QStringLiteral("*"), Token::Superscript}});
            flow->add({{QStringLiteral("= {"), Token::Text}});
            flow->newLine();
            for (const Word &word : std::as_const(words))
                flow->add(wordTokens(word, true),
                          source ? [this, word](int) { addToLanguage(word); } : std::function<void(int)>());
            flow->add({{QStringLiteral("..."), Token::Text}}, source ? [this](int) {
                m_languageHasDots = true;
                updateLanguage();
            } : std::function<void(int)>());
            flow->newLine();
            flow->add({{QStringLiteral("}"), Token::Text}});
        }
    }

    void updateLanguage()
    {
        m_languageFlow->clear();
        m_languageFlow->add({{QStringLiteral("L"), Token::Italic}});
        m_languageFlow->add({{QStringLiteral("= {"), Token::Text}});
        m_languageFlow->newLine();
        for (qsizetype i = 0; i < m_language.size(); ++i)
            m_languageFlow->add(wordTokens(m_language[i], i + 1 < m_language.size() || m_languageHasDots), [this, i](int) {
                m_language.removeAt(i);
                updateLanguage();
            });
        if (m_languageHasDots)
            m_languageFlow->add({{QStringLiteral("..."), Token::Text}}, [this](int) {
                m_languageHasDots = false;
                updateLanguage();
            });
        m_languageFlow->newLine();
        m_languageFlow->add({{QStringLiteral("}"), Token::Text}});
        m_languageMore->setVisible(m_languageHasDots);
    }

    /// Splits a translated text like "<i>L<sub>1</sub></i> = all words of <i>A<sup>*</sup></i> that" into tokens.
    static void addMarkup(TokenFlow *flow, const QString &html)
    {
        static const QRegularExpression part(QStringLiteral("<(/?)(\\w+)>|([^<]+)"));
        QStringList open;
        QList<Token> word;
        const auto flush = [&] {
            if (!word.isEmpty())
                flow->add(word);
            word.clear();
        };
        auto matches = part.globalMatch(html);
        while (matches.hasNext()) {
            const auto match = matches.next();
            if (!match.captured(2).isEmpty()) {
                if (match.captured(1).isEmpty())
                    open.append(match.captured(2));
                else if (!open.isEmpty())
                    open.removeLast();
                continue;
            }
            const Token::Style style = open.contains(QLatin1String("sub")) ? Token::Subscript
                : open.contains(QLatin1String("sup"))                      ? Token::Superscript
                : open.contains(QLatin1String("i"))                        ? Token::Italic
                                                                           : Token::Text;
            const QStringList pieces = match.captured(3).split(QLatin1Char(' '));
            for (qsizetype i = 0; i < pieces.size(); ++i) {
                if (i > 0)
                    flush();
                if (!pieces[i].isEmpty())
                    word.append({pieces[i], style});
            }
        }
        flush();
    }

    void updateFilters()
    {
        const auto select = [this](int id) { m_filterGroup->button(id)->setChecked(true); };
        /// clickable character that can be replaced by another one
        const auto addVariable = [this, select](TokenFlow *flow, QString &variable, int id) {
            flow->add({{variable, Token::Chip}}, [this, &variable, select, id](int) {
                chooseCharacter(this, m_alphabet, [this, &variable, select, id](const QString &character) {
                    variable = character;
                    select(id);
                    resetFilterWords();
                });
            });
        };
        for (TokenFlow *flow : std::as_const(m_filterFlows))
            flow->clear();
        TokenFlow *flow = m_filterFlows[0];
        addMarkup(flow, T("LANGUAGES.ALLWORDSSTARTINGWITH"));
        addVariable(flow, m_filterStart, 1);
        addMarkup(flow, T("LANGUAGES.ALLWORDSSTARTINGWITHEND"));

        flow = m_filterFlows[1];
        addMarkup(flow, T("LANGUAGES.ALLWORDSSHORTERTHEN"));
        flow->add({{QString::number(m_filterLength) + QStringLiteral(" ▾"), Token::Chip}}, [this, select](int) {
            chooseCharacter(this, {QStringLiteral("1"), QStringLiteral("2"), QStringLiteral("3"), QStringLiteral("4"),
                                   QStringLiteral("5")},
                            [this, select](const QString &length) {
                                m_filterLength = length.toInt();
                                select(2);
                                resetFilterWords();
                            });
        });
        addMarkup(flow, T("LANGUAGES.ALLWORDSSHORTERTHENEND"));

        flow = m_filterFlows[2];
        addMarkup(flow, T("LANGUAGES.ALLWORDSCONTAINING"));
        for (int i = 0; i < m_filterPart.size(); ++i)
            flow->add({{m_filterPart[i], Token::Chip}}, [this, i, select](int) {
                m_filterPart.removeAt(i);
                select(3);
                resetFilterWords();
            });
        flow->add({{QStringLiteral("+"), Token::Chip}}, [this, select](int) {
            chooseCharacter(this, m_alphabet, [this, select](const QString &character) {
                m_filterPart.append(character);
                select(3);
                resetFilterWords();
            });
        });
        addMarkup(flow, T("LANGUAGES.ALLWORDSCONTAININGEND"));

        flow = m_filterFlows[3];
        addMarkup(flow, T("LANGUAGES.ALLWORDSSAMEAMOUNT"));
        addVariable(flow, m_filterFirst, 4);
        addMarkup(flow, T("LANGUAGES.ALLWORDSSAMEAMOUNTAND"));
        addVariable(flow, m_filterSecond, 4);
        addMarkup(flow, T("LANGUAGES.ALLWORDSSAMEAMOUNTEND"));
        const bool several = m_alphabet.size() > 1;
        flow->setVisible(several);
        m_filterGroup->button(4)->setVisible(several);
        updateFilterWords();
    }

    void updateFilterWords()
    {
        const int id = m_filterGroup->checkedId();
        m_filterFlow->setVisible(id > 0);
        m_filterFlow->clear();
        m_filterMore->setVisible(false);
        if (id <= 0)
            return;
        LanguageFilter filter;
        filter.kind = LanguageFilter::Kind(id); // StartsWith, MaximumLength, Contains, SameAmount
        filter.first = id == LanguageFilter::StartsWith ? m_filterStart : m_filterFirst;
        filter.second = m_filterSecond;
        filter.length = m_filterLength;
        filter.part = m_filterPart;
        const WordList list = enumerateWords(m_alphabet, m_filterCount, filter);
        m_filterFlow->add({{QStringLiteral("L"), Token::Italic}, {QString::number(id), Token::Subscript}});
        m_filterFlow->add({{QStringLiteral("= {"), Token::Text}});
        m_filterFlow->newLine();
        for (qsizetype i = 0; i < list.words.size(); ++i)
            m_filterFlow->add(wordTokens(list.words[i], i + 1 < list.words.size() || list.hasMore));
        if (list.hasMore)
            m_filterFlow->add({{QStringLiteral("..."), Token::Text}});
        m_filterFlow->newLine();
        m_filterFlow->add({{QStringLiteral("}"), Token::Text}});
        m_filterMore->setVisible(list.hasMore);
    }

    QTabWidget *m_tabs;
    QList<std::pair<QLabel *, QString>> m_labels;
    QList<std::pair<QPushButton *, QString>> m_buttons;

    QButtonGroup *m_alphabetGroup;
    QList<TokenFlow *> m_alphabetFlows;
    QLabel *m_userCaption;
    QLineEdit *m_userInput;
    QPushButton *m_toWord;
    TokenFlow *m_wordAlphabet, *m_wordFlow, *m_lengthFlow, *m_setAlphabet, *m_setFlow, *m_languageAlphabet,
        *m_sourceFlow, *m_languageFlow, *m_filterFlow;
    QButtonGroup *m_filterGroup;
    QList<TokenFlow *> m_filterFlows;
    QPushButton *m_languageMore, *m_filterMore;

    int m_selected = 0;
    QStringList m_userAlphabet;
    QStringList m_alphabet;
    Word m_word;
    int m_wordSetCount = WordStep;
    QList<Word> m_language;
    bool m_languageHasDots = false;
    QString m_filterStart, m_filterFirst, m_filterSecond;
    int m_filterLength = 3;
    Word m_filterPart;
    int m_filterCount = LanguageStep;
};

} // namespace

Module *createLanguagesModule(QWidget *parent) { return new LanguagesModule(parent); }

} // namespace flaci::gui
