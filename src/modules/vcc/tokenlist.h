// List of the scanner tokens: cards with name and regular expression, ordered by drag & drop.
#pragma once
#include "core/grammar.h"

#include <QScrollArea>

class QVBoxLayout;

namespace flaci::gui {

class TokenCard;

class TokenList : public QScrollArea {
    Q_OBJECT
public:
    explicit TokenList(QWidget *parent = nullptr);

    const QList<LexRule> &tokens() const { return m_tokens; }
    void setTokens(const QList<LexRule> &tokens); ///< does not emit edited(); keeps the selection
    void setReadOnly(bool readOnly);
    void retranslate();

    int selected() const { return m_selected; }
    void select(int index);

    QString addToken(); ///< inserts "tokenN" at the top and returns its name
    void removeToken(int index);
    void renameToken(int index, const QString &name);
    void setExpression(int index, const QString &expression);
    void moveToken(int from, int to); ///< in front of position `to`
    void commitEditing();             ///< applies texts that are still being typed

signals:
    void edited(); ///< the user changed tokens()
    /// No other token is called `name` any more; a null `newName` means it was removed.
    void renamed(const QString &name, const QString &newName);

protected:
    bool eventFilter(QObject *object, QEvent *event) override;

private:
    friend class TokenCard;
    void rebuild();
    bool contains(const QString &name) const;
    int cardAt(const QPoint &position) const;
    int dropIndex(int y) const;

    QList<LexRule> m_tokens;
    QList<TokenCard *> m_cards;
    QWidget *m_area;
    QVBoxLayout *m_layout;
    QWidget *m_marker;
    int m_selected = -1;
    bool m_readOnly = false;
    int m_dragged = -1;
    bool m_dragging = false;
    QPoint m_pressed;
};

} // namespace flaci::gui
