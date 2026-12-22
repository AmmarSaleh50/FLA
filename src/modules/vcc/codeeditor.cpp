#include "codeeditor.h"

#include <QPainter>
#include <QPaintEvent>
#include <QTextBlock>

namespace flaci::gui {

// --- highlighting -----------------------------------------------------------------------------------

namespace {

enum class Token { Keyword, Atom, Number, String, Comment, Expression, Definition };

/// Colours of the default theme of CodeMirror.
QColor colorOf(Token token)
{
    switch (token) {
    case Token::Keyword: return {0x77, 0x00, 0x88};
    case Token::Atom: return {0x22, 0x11, 0x99};
    case Token::Number: return {0x11, 0x66, 0x44};
    case Token::String: return {0xaa, 0x11, 0x11};
    case Token::Comment: return {0xaa, 0x55, 0x00};
    case Token::Expression: return {0xff, 0x55, 0x00};
    case Token::Definition: return {0x00, 0x00, 0xff};
    }
    return {};
}

/// Construct continued on the next line.
enum State { Normal = 0, InComment = 1, InTemplate = 2 };

} // namespace

void JavaScriptHighlighter::highlightBlock(const QString &text)
{
    static const QRegularExpression token(
        QStringLiteral(R"((?<comment>//.*|/\*)|(?<string>"(?:[^"\\]|\\.)*"?|'(?:[^'\\]|\\.)*'?)|(?<template>`))"
                       R"(|(?<number>\b(?:0[xX][0-9a-fA-F]+|\d+(?:\.\d*)?(?:[eE][+-]?\d+)?)\b))"
                       R"(|(?<word>[A-Za-z_$][\w$]*)|(?<slash>/)|(?<space>\s+)|(?<other>.))"));
    static const QRegularExpression expression(QStringLiteral(R"(/(?:[^/\\\[]|\\.|\[(?:[^\]\\]|\\.)*\])+/[a-z]*)"));
    static const QSet<QString> keywords{
        "break", "case", "catch", "class", "const", "continue", "debugger", "default", "delete", "do", "else",
        "export", "extends", "finally", "for", "function", "if", "import", "in", "instanceof", "let", "new", "return",
        "super", "switch", "this", "throw", "try", "typeof", "var", "void", "while", "with", "yield"};
    static const QSet<QString> atoms{"true", "false", "null", "undefined", "NaN", "Infinity"};

    const auto paint = [this](qsizetype start, qsizetype end, Token kind) {
        setFormat(int(start), int(end - start), colorOf(kind));
    };
    // Returns the position behind a construct that may span several lines.
    const auto closeAt = [&](qsizetype from, qsizetype start, State state) {
        static const QRegularExpression commentEnd(QStringLiteral(R"(\*/)"));
        static const QRegularExpression templateEnd(QStringLiteral(R"((?<!\\)(?:\\\\)*`)"));
        const QRegularExpressionMatch match = (state == InComment ? commentEnd : templateEnd).match(text, from);
        const qsizetype end = match.hasMatch() ? match.capturedEnd() : text.size();
        paint(start, end, state == InComment ? Token::Comment : Token::String);
        setCurrentBlockState(match.hasMatch() ? Normal : state);
        return end;
    };

    setCurrentBlockState(Normal);
    qsizetype position = 0;
    if (const int previous = previousBlockState(); previous == InComment || previous == InTemplate)
        position = closeAt(0, 0, State(previous));

    bool operand = true; // a "/" starts a regular expression here
    bool definition = false;
    while (position < text.size()) {
        const QRegularExpressionMatch match =
            token.match(text, position, QRegularExpression::NormalMatch, QRegularExpression::AnchorAtOffsetMatchOption);
        if (!match.hasMatch())
            break;
        const qsizetype start = position;
        position = match.capturedEnd();
        if (match.hasCaptured(u"space"))
            continue;
        if (match.hasCaptured(u"comment")) {
            if (match.captured() == QLatin1String("/*"))
                position = closeAt(position, start, InComment);
            else
                paint(start, position, Token::Comment);
            continue;
        }
        if (match.hasCaptured(u"slash") && operand) {
            const QRegularExpressionMatch literal =
                expression.match(text, start, QRegularExpression::NormalMatch, QRegularExpression::AnchorAtOffsetMatchOption);
            if (literal.hasMatch()) {
                position = literal.capturedEnd();
                paint(start, position, Token::Expression);
                operand = false;
                continue;
            }
        }
        const bool defines = std::exchange(definition, false);
        if (match.hasCaptured(u"template")) {
            position = closeAt(position, start, InTemplate);
            operand = false;
        } else if (match.hasCaptured(u"string")) {
            paint(start, position, Token::String);
            operand = false;
        } else if (match.hasCaptured(u"number")) {
            paint(start, position, Token::Number);
            operand = false;
        } else if (match.hasCaptured(u"word")) {
            const QString word = match.captured();
            const bool property = start > 0 && text[start - 1] == QLatin1Char('.');
            if (!property && keywords.contains(word)) {
                paint(start, position, Token::Keyword);
                definition = word == QLatin1String("var") || word == QLatin1String("let")
                    || word == QLatin1String("const") || word == QLatin1String("function");
                operand = word != QLatin1String("this") && word != QLatin1String("super");
                continue;
            }
            if (!property && atoms.contains(word))
                paint(start, position, Token::Atom);
            else if (defines)
                paint(start, position, Token::Definition);
            operand = false;
        } else {
            const QChar c = text[start];
            operand = c != QLatin1Char(')') && c != QLatin1Char(']') && c != QLatin1Char('}');
        }
    }
}

// --- editor -----------------------------------------------------------------------------------------

class CodeEditor::Gutter : public QWidget {
public:
    explicit Gutter(CodeEditor *editor) : QWidget(editor), m_editor(editor) {}

protected:
    void paintEvent(QPaintEvent *event) override { m_editor->paintGutter(event); }

private:
    CodeEditor *m_editor;
};

CodeEditor::CodeEditor(Language language, QWidget *parent) : QPlainTextEdit(parent), m_gutter(new Gutter(this))
{
    // set as style sheet because the one of the application defines a font for all widgets
    setStyleSheet(QStringLiteral("QPlainTextEdit { font-family: Consolas, 'DejaVu Sans Mono', monospace;"
                                 " font-size: 14px; border: none; }"));
    ensurePolished();
    setTabStopDistance(4 * fontMetrics().horizontalAdvance(QLatin1Char(' ')));
    if (language == Language::JavaScript)
        new JavaScriptHighlighter(document());
    connect(this, &QPlainTextEdit::blockCountChanged, this, &CodeEditor::updateGutter);
    connect(this, &QPlainTextEdit::updateRequest, m_gutter, [this](const QRect &rect, int dy) {
        if (dy)
            m_gutter->scroll(0, dy);
        else
            m_gutter->update(0, rect.y(), m_gutter->width(), rect.height());
    });
    updateGutter();
}

void CodeEditor::showText(const QString &text)
{
    if (text == toPlainText())
        return;
    {
        const QSignalBlocker blocker(this);
        setPlainText(text);
    }
    updateGutter();
    viewport()->update();
    m_gutter->update();
}

void CodeEditor::updateGutter()
{
    const int digits = std::max(2, int(QString::number(blockCount()).size()));
    const int width = digits * fontMetrics().horizontalAdvance(QLatin1Char('9')) + 10;
    setViewportMargins(width, 0, 0, 0);
    const QRect area = contentsRect();
    m_gutter->setGeometry(area.left(), area.top(), width, area.height());
}

void CodeEditor::resizeEvent(QResizeEvent *event)
{
    QPlainTextEdit::resizeEvent(event);
    updateGutter();
}

void CodeEditor::paintGutter(QPaintEvent *event)
{
    QPainter painter(m_gutter);
    painter.fillRect(event->rect(), QColor(0xf7, 0xf7, 0xf7));
    painter.fillRect(m_gutter->width() - 1, event->rect().top(), 1, event->rect().height(), QColor(0xdd, 0xdd, 0xdd));
    painter.setPen(QColor(0x99, 0x99, 0x99));
    painter.setFont(font());
    QTextBlock block = firstVisibleBlock();
    qreal top = blockBoundingGeometry(block).translated(contentOffset()).top();
    for (; block.isValid() && top <= event->rect().bottom(); block = block.next()) {
        const QRectF line(0, top, m_gutter->width() - 5, fontMetrics().height());
        painter.drawText(line, Qt::AlignRight | Qt::AlignVCenter, QString::number(block.blockNumber() + 1));
        top += blockBoundingRect(block).height();
    }
}

} // namespace flaci::gui
