#include "grammartext.h"
#include "gui/theme.h"

#include <QPaintEvent>
#include <QPainter>
#include <QSyntaxHighlighter>
#include <QTextBlock>

namespace flaci::gui {

namespace {

bool isWordCharacter(const QString &text, qsizetype position)
{
    if (position < 0 || position >= text.size())
        return false;
    const char16_t c = text[position].unicode();
    return (c >= u'0' && c <= u'9') || (c >= u'A' && c <= u'Z') || (c >= u'a' && c <= u'z') || c == u'_';
}

struct Name {
    QString text;
    HighlightSpan::Style style;
    bool wholeWord;
};

QList<Name> highlightedNames(const QStringList &nonterminals, const QStringList &terminals)
{
    QList<Name> names{{QStringLiteral("EPSILON"), HighlightSpan::Epsilon, true},
                      {QStringLiteral("ASCII"), HighlightSpan::Epsilon, true}};
    for (const QString &name : nonterminals)
        names.append({name, HighlightSpan::Nonterminal, true});
    for (const QString &name : terminals)
        if (name != QLatin1String("ASCII"))
            names.append({name, HighlightSpan::Terminal, false});
    // the original prefers nonterminals to keywords and keywords to terminals of the same length
    const auto rank = [](HighlightSpan::Style style) {
        return style == HighlightSpan::Nonterminal ? 0 : style == HighlightSpan::Epsilon ? 1 : 2;
    };
    std::stable_sort(names.begin(), names.end(), [&](const Name &a, const Name &b) {
        return a.text.size() != b.text.size() ? a.text.size() > b.text.size() : rank(a.style) < rank(b.style);
    });
    names.prepend({QStringLiteral("->"), HighlightSpan::Arrow, false});
    names.prepend({QStringLiteral("|"), HighlightSpan::Stroke, false});
    return names;
}

QList<HighlightSpan> highlight(const QString &line, const QList<Name> &names)
{
    QList<HighlightSpan> spans;
    for (qsizetype position = 0; position < line.size();) {
        qsizetype length = 0;
        for (const Name &name : names) {
            const bool blank = name.wholeWord && line[position] == QLatin1Char(' ');
            const qsizetype start = position + (blank ? 1 : 0);
            if (name.text.isEmpty() || !QStringView(line).mid(start).startsWith(name.text))
                continue;
            const qsizetype end = start + name.text.size();
            if (name.wholeWord && isWordCharacter(line, end - 1) == isWordCharacter(line, end))
                continue;
            spans.append({int(start), int(name.text.size()), name.style});
            length = end - position;
            break;
        }
        position += std::max<qsizetype>(length, 1);
    }
    return spans;
}

} // namespace

QList<HighlightSpan> highlightLine(const QString &line, const QStringList &nonterminals,
                                   const QStringList &terminals)
{
    return highlight(line, highlightedNames(nonterminals, terminals));
}

class GrammarTextEdit::Gutter : public QWidget {
public:
    explicit Gutter(GrammarTextEdit *editor) : QWidget(editor), m_editor(editor) {}
protected:
    void paintEvent(QPaintEvent *event) override { m_editor->paintGutter(event->rect()); }
private:
    GrammarTextEdit *m_editor;
};

class GrammarTextEdit::Highlighter : public QSyntaxHighlighter {
public:
    using QSyntaxHighlighter::QSyntaxHighlighter;
    QStringList nonterminals;
    QStringList terminals;
    QList<Name> names = highlightedNames({}, {});

protected:
    void highlightBlock(const QString &text) override
    {
        for (const HighlightSpan &span : highlight(text, names)) {
            QTextCharFormat format;
            switch (span.style) {
            case HighlightSpan::Epsilon: format.setForeground(color::Epsilon()); break;
            case HighlightSpan::Nonterminal: format.setForeground(color::Nonterminal()); break;
            case HighlightSpan::Stroke: format.setFontWeight(QFont::Bold); break;
            case HighlightSpan::Terminal:
            case HighlightSpan::Arrow: format.setForeground(color::Strong()); break;
            }
            setFormat(span.start, span.length, format);
        }
    }
};

GrammarTextEdit::GrammarTextEdit(QWidget *parent) : QPlainTextEdit(parent)
{
    setThemedStyle(this, QStringLiteral("QPlainTextEdit { border: none; border-radius: 0; font-family: @MonoFont; font-size: 18px; }"));
    m_gutter = new Gutter(this);
    m_highlighter = new Highlighter(document());
    connect(&ThemeNotifier::instance(), &ThemeNotifier::changed, m_highlighter, &QSyntaxHighlighter::rehighlight);
    connect(this, &QPlainTextEdit::blockCountChanged, this, &GrammarTextEdit::updateGutterWidth);
    connect(this, &QPlainTextEdit::updateRequest, this, [this](const QRect &rect, int dy) {
        if (dy)
            m_gutter->scroll(0, dy);
        else
            m_gutter->update(0, rect.y(), m_gutter->width(), rect.height());
    });
    updateGutterWidth();
}

void GrammarTextEdit::replaceText(const QString &text)
{
    if (text == toPlainText())
        return;
    QTextCursor cursor(document());
    cursor.select(QTextCursor::Document);
    cursor.insertText(text);
}

void GrammarTextEdit::setSymbols(const QStringList &nonterminals, const QStringList &terminals)
{
    if (nonterminals == m_highlighter->nonterminals && terminals == m_highlighter->terminals)
        return;
    m_highlighter->nonterminals = nonterminals;
    m_highlighter->terminals = terminals;
    m_highlighter->names = highlightedNames(nonterminals, terminals);
    m_highlighter->rehighlight();
}

void GrammarTextEdit::updateGutterWidth()
{
    const int digits = int(QString::number(std::max(1, blockCount())).size());
    const int width = std::max(20, digits * fontMetrics().horizontalAdvance(QLatin1Char('9'))) + 9;
    setViewportMargins(width, 0, 0, 0);
    m_gutter->setGeometry(0, 0, width, height());
}

void GrammarTextEdit::resizeEvent(QResizeEvent *event)
{
    QPlainTextEdit::resizeEvent(event);
    updateGutterWidth();
}

void GrammarTextEdit::paintGutter(const QRect &area)
{
    static const ThemeColor GutterColor = color::SurfaceDim;
    QPainter painter(m_gutter);
    painter.fillRect(area, GutterColor());
    painter.setPen(color::Border());
    painter.drawLine(m_gutter->width() - 1, area.top(), m_gutter->width() - 1, area.bottom());
    painter.setPen(color::Weak());
    painter.setFont(font());
    QTextBlock block = firstVisibleBlock();
    while (block.isValid()) {
        const QRectF line = blockBoundingGeometry(block).translated(contentOffset());
        if (line.top() > area.bottom())
            break;
        painter.drawText(QRectF(0, line.top(), m_gutter->width() - 4, fontMetrics().height()), Qt::AlignRight,
                         QString::number(block.blockNumber() + 1));
        block = block.next();
    }
}

} // namespace flaci::gui
