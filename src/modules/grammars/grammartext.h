// Text editor for the BNF notation with line numbers and syntax highlighting.
#pragma once
#include "core/grammar.h"

#include <QPlainTextEdit>

namespace flaci::gui {

struct HighlightSpan {
    enum Style { Epsilon, Nonterminal, Terminal, Arrow, Stroke };
    int start = 0;
    int length = 0;
    Style style = Terminal;
    bool operator==(const HighlightSpan &) const = default;
};
/// Tokens of one line; longer names take precedence over shorter ones.
QList<HighlightSpan> highlightLine(const QString &line, const QStringList &nonterminals,
                                   const QStringList &terminals);

class GrammarTextEdit : public QPlainTextEdit {
    Q_OBJECT
public:
    explicit GrammarTextEdit(QWidget *parent = nullptr);

    /// Replaces the content; can be undone in the text editor.
    void replaceText(const QString &text);
    void setSymbols(const QStringList &nonterminals, const QStringList &terminals);

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    class Gutter;
    class Highlighter;
    void paintGutter(const QRect &area);
    void updateGutterWidth();
    Gutter *m_gutter;
    Highlighter *m_highlighter;
};

} // namespace flaci::gui
