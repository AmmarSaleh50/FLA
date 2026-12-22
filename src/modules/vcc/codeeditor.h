// Text editor with line numbers and optional JavaScript highlighting.
#pragma once
#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QSyntaxHighlighter>

namespace flaci::gui {

class JavaScriptHighlighter : public QSyntaxHighlighter {
public:
    using QSyntaxHighlighter::QSyntaxHighlighter;

protected:
    void highlightBlock(const QString &text) override;
};

class CodeEditor : public QPlainTextEdit {
    Q_OBJECT
public:
    enum class Language { Text, JavaScript };
    explicit CodeEditor(Language language, QWidget *parent = nullptr);

    /// Replaces the text without emitting textChanged(); an equal text keeps cursor and undo history.
    void showText(const QString &text);

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    class Gutter;
    void updateGutter();
    void paintGutter(QPaintEvent *event);

    QWidget *m_gutter;
};

} // namespace flaci::gui
