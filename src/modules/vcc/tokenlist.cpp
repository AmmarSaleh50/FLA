#include "tokenlist.h"
#include "core/i18n.h"
#include "gui/theme.h"

#include <QApplication>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QRegularExpressionValidator>
#include <QScrollBar>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace flaci::gui {

namespace {

const QString IgnoreToken = QStringLiteral("IGNORE");
constexpr int TypingDelay = 500;

} // namespace

/// Card of one token. The index is passed by the list because cards move.
class TokenCard : public QFrame {
public:
    TokenCard(TokenList *list, const LexRule &token) : m_list(list)
    {
        setObjectName(QStringLiteral("tokenCard"));
        setAttribute(Qt::WA_StyledBackground);
        m_timer.setSingleShot(true);
        m_timer.setInterval(TypingDelay);
        connect(&m_timer, &QTimer::timeout, this, [this] { apply(false); });

        auto *layout = new QGridLayout(this);
        layout->setContentsMargins(10, 8, 10, 8);
        layout->setVerticalSpacing(2);
        layout->addWidget(new QLabel(QStringLiteral("Token:")), 0, 0);
        layout->addWidget(new QLabel(QStringLiteral("Expression:")), 1, 0);
        if (token.name == IgnoreToken) {
            auto *label = new QLabel(token.name);
            label->setStyleSheet(QStringLiteral("font-weight: bold; padding-left: 4px;"));
            layout->addWidget(label, 0, 1);
        } else {
            m_name = createField(token.name, QStringLiteral("tokenName"));
            // blanks separate the symbols of a rule in the generator
            static const QRegularExpression name(QStringLiteral("\\S*"));
            m_name->setValidator(new QRegularExpressionValidator(name, m_name));
            layout->addWidget(m_name, 0, 1);
        }
        m_expression = createField(token.expression, QStringLiteral("tokenExpression"));
        layout->addWidget(m_expression, 1, 1);
        layout->setColumnStretch(1, 1);

        m_delete = iconButton(0xf014, T("DELETE"));
        m_delete->setIconSize({18, 18});
        m_delete->setFixedSize(28, 28);
        QSizePolicy policy = m_delete->sizePolicy();
        policy.setRetainSizeWhenHidden(true);
        m_delete->setSizePolicy(policy);
        layout->addWidget(m_delete, 0, 2);
        connect(m_delete, &QToolButton::clicked, m_list, [this] { m_list->removeToken(index()); });

        if (token.name == IgnoreToken) {
            m_hint = new QLabel(T("TDIAG.IGNOREHINT"));
            m_hint->setWordWrap(true);
            m_hint->setStyleSheet(QStringLiteral("font-size: 11px; font-style: italic;"));
            layout->addWidget(m_hint, 2, 0, 1, 3);
        }
        setSelected(false);
    }

    void setSelected(bool selected)
    {
        setStyleSheet(QStringLiteral("#tokenCard { background: #fff6c6; border: 1px solid %1; border-radius: 10px; }"
                                     "#tokenCard QLineEdit { background: transparent; border: none; padding: 1px 2px; }"
                                     "#tokenCard QLineEdit:hover, #tokenCard QLineEdit:focus { background: white; }"
                                     "#tokenName { font-weight: bold; }")
                          .arg(selected ? QStringLiteral("red") : QStringLiteral("#333")));
        m_delete->setVisible(selected && !m_readOnly);
    }

    void setReadOnly(bool readOnly)
    {
        m_readOnly = readOnly;
        if (m_name)
            m_name->setReadOnly(readOnly);
        m_expression->setReadOnly(readOnly);
        if (readOnly)
            m_delete->hide();
    }

    void retranslate()
    {
        m_delete->setToolTip(T("DELETE"));
        if (m_hint)
            m_hint->setText(T("TDIAG.IGNOREHINT"));
    }

    void focusName()
    {
        QLineEdit *field = m_name ? m_name : m_expression;
        field->setFocus();
        field->selectAll();
    }

    // An equal text must keep its cursor.
    void showName(const QString &name)
    {
        if (m_name && m_name->text() != name)
            m_name->setText(name);
    }
    void showExpression(const QString &expression)
    {
        if (m_expression->text() != expression)
            m_expression->setText(expression);
    }

    /// Unfinished names are only applied if they cannot be confused with another token.
    void apply(bool finished)
    {
        m_timer.stop();
        const int position = index();
        if (position < 0 || m_readOnly)
            return;
        m_list->setExpression(position, m_expression->text());
        if (!m_name)
            return;
        const QString name = m_name->text(), current = m_list->tokens()[position].name;
        if (name == current)
            return;
        if (name.isEmpty()) {
            if (finished)
                m_name->setText(current);
        } else if (finished || (name != IgnoreToken && !m_list->contains(name))) {
            m_list->renameToken(position, name);
        }
    }

private:
    int index() const { return int(m_list->m_cards.indexOf(this)); }

    QLineEdit *createField(const QString &text, const QString &name)
    {
        auto *field = new QLineEdit(text);
        field->setObjectName(name);
        connect(field, &QLineEdit::textEdited, this, [this] { m_timer.start(); });
        connect(field, &QLineEdit::editingFinished, this, [this] { apply(true); });
        field->installEventFilter(m_list);
        return field;
    }

    TokenList *m_list;
    QLineEdit *m_name = nullptr;
    QLineEdit *m_expression;
    QToolButton *m_delete;
    QLabel *m_hint = nullptr;
    QTimer m_timer;
    bool m_readOnly = false;
};

TokenList::TokenList(QWidget *parent) : QScrollArea(parent), m_area(new QWidget)
{
    setFrameShape(QFrame::NoFrame);
    setWidgetResizable(true);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_layout = new QVBoxLayout(m_area);
    m_layout->setContentsMargins(15, 20, 15, 20);
    m_layout->setSpacing(10);
    m_layout->addStretch();
    setWidget(m_area);
    m_area->installEventFilter(this);
    m_marker = new QWidget(m_area);
    m_marker->setStyleSheet(QStringLiteral("background: %1;").arg(color::Primary.name()));
    m_marker->hide();
}

void TokenList::setTokens(const QList<LexRule> &tokens)
{
    // like the original: the selection follows the name, else the expression
    const LexRule previous = m_tokens.value(m_selected);
    m_tokens = tokens;
    int selection = -1;
    if (m_selected >= 0) {
        for (int i = 0; i < tokens.size(); ++i) {
            if (tokens[i].name == previous.name) {
                selection = i;
                break;
            }
            if (selection < 0 && tokens[i].expression == previous.expression)
                selection = i;
        }
    }
    rebuild();
    m_selected = -1;
    select(selection);
}

void TokenList::rebuild()
{
    m_dragged = -1;
    m_dragging = false;
    m_marker->hide();
    // Hiding a card ends the editing of its fields, which must not have an effect any more.
    const QList<TokenCard *> previous = std::exchange(m_cards, {});
    for (TokenCard *card : previous) {
        card->hide();
        card->deleteLater(); // may be the sender of the current signal
    }
    for (const LexRule &token : std::as_const(m_tokens)) {
        auto *card = new TokenCard(this, token);
        card->setReadOnly(m_readOnly);
        m_layout->insertWidget(int(m_cards.size()), card);
        m_cards.append(card);
    }
}

void TokenList::setReadOnly(bool readOnly)
{
    m_readOnly = readOnly;
    for (TokenCard *card : std::as_const(m_cards))
        card->setReadOnly(readOnly);
}

void TokenList::retranslate()
{
    for (TokenCard *card : std::as_const(m_cards))
        card->retranslate();
}

void TokenList::select(int index)
{
    if (index == m_selected)
        return;
    if (m_selected >= 0 && m_selected < m_cards.size())
        m_cards[m_selected]->setSelected(false);
    m_selected = index < m_cards.size() ? index : -1;
    if (m_selected >= 0)
        m_cards[m_selected]->setSelected(true);
}

bool TokenList::contains(const QString &name) const
{
    return std::any_of(m_tokens.begin(), m_tokens.end(), [&name](const LexRule &t) { return t.name == name; });
}

QString TokenList::addToken()
{
    commitEditing();
    int number = 1;
    while (contains(QStringLiteral("token%1").arg(number)))
        ++number;
    const QString name = QStringLiteral("token%1").arg(number);
    m_tokens.prepend({QString(), name});
    rebuild();
    m_selected = -1;
    select(0);
    emit edited();
    // after the layout and the click that caused this are done
    QTimer::singleShot(0, this, [this] {
        verticalScrollBar()->setValue(0);
        if (!m_cards.isEmpty())
            m_cards.first()->focusName();
    });
    return name;
}

void TokenList::removeToken(int index)
{
    commitEditing();
    if (index < 0 || index >= m_tokens.size())
        return;
    const QString name = m_tokens.takeAt(index).name;
    rebuild();
    m_selected = -1;
    if (!contains(name))
        emit renamed(name, QString());
    emit edited();
}

void TokenList::renameToken(int index, const QString &name)
{
    if (index < 0 || index >= m_tokens.size() || name.isEmpty() || m_tokens[index].name == name)
        return;
    const QString previous = std::exchange(m_tokens[index].name, name);
    if (name == IgnoreToken) { // shown differently
        rebuild();
        select(std::exchange(m_selected, -1));
    } else {
        m_cards[index]->showName(name);
    }
    if (!contains(previous))
        emit renamed(previous, name);
    emit edited();
}

void TokenList::setExpression(int index, const QString &expression)
{
    if (index < 0 || index >= m_tokens.size() || m_tokens[index].expression == expression)
        return;
    m_tokens[index].expression = expression;
    m_cards[index]->showExpression(expression);
    emit edited();
}

void TokenList::moveToken(int from, int to)
{
    commitEditing();
    if (from < 0 || from >= m_tokens.size() || to < 0 || to > m_tokens.size())
        return;
    if (to > from)
        --to;
    if (to == from)
        return;
    m_tokens.move(from, to);
    rebuild();
    m_selected = -1;
    select(to);
    emit edited();
}

void TokenList::commitEditing()
{
    const QList<TokenCard *> cards = m_cards; // renaming to IGNORE replaces the cards
    for (TokenCard *card : cards)
        card->apply(true);
}

// --- mouse ------------------------------------------------------------------------------------------

int TokenList::cardAt(const QPoint &position) const
{
    for (int i = 0; i < m_cards.size(); ++i)
        if (m_cards[i]->geometry().contains(position))
            return i;
    return -1;
}

int TokenList::dropIndex(int y) const
{
    int index = 0;
    while (index < m_cards.size() && m_cards[index]->geometry().center().y() < y)
        ++index;
    return index;
}

bool TokenList::eventFilter(QObject *object, QEvent *event)
{
    if (object != m_area) { // fields of the cards
        if (event->type() == QEvent::FocusIn)
            for (int i = 0; i < m_cards.size(); ++i)
                if (m_cards[i]->isAncestorOf(static_cast<QWidget *>(object)))
                    select(i);
        return QScrollArea::eventFilter(object, event);
    }
    // Presses on the free space of a card are passed on to the area.
    switch (event->type()) {
    case QEvent::MouseButtonPress: {
        const auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() != Qt::LeftButton)
            break;
        m_pressed = mouse->position().toPoint();
        m_area->setFocus();
        m_dragged = cardAt(m_pressed);
        select(m_dragged);
        return true;
    }
    case QEvent::MouseMove: {
        const QPoint position = static_cast<QMouseEvent *>(event)->position().toPoint();
        if (m_dragged < 0 || m_readOnly)
            break;
        if (!m_dragging && (position - m_pressed).manhattanLength() < QApplication::startDragDistance())
            break;
        m_dragging = true;
        m_area->setCursor(Qt::ClosedHandCursor);
        const int target = dropIndex(position.y());
        const int y = target < m_cards.size() ? m_cards[target]->y() - 7 : m_cards.last()->geometry().bottom() + 4;
        m_marker->setGeometry(15, y, m_area->width() - 30, 4);
        m_marker->show();
        m_marker->raise();
        ensureVisible(0, position.y(), 0, 40);
        return true;
    }
    case QEvent::MouseButtonRelease: {
        const int from = std::exchange(m_dragged, -1);
        if (!std::exchange(m_dragging, false))
            break;
        m_area->unsetCursor();
        m_marker->hide();
        moveToken(from, dropIndex(static_cast<QMouseEvent *>(event)->position().toPoint().y()));
        return true;
    }
    default: break;
    }
    return QScrollArea::eventFilter(object, event);
}

} // namespace flaci::gui
