// Tool bar and side panels of the compiler editor.
#pragma once
#include "generator/generator.h"

#include <QWidget>

class QCheckBox;
class QHBoxLayout;
class QLabel;
class QPushButton;
class QStackedWidget;
class QTableWidget;
class QTextBrowser;
class QVBoxLayout;

namespace flaci::gui {

class CodeEditor;

/// Coloured bar with white text and buttons.
class ToolBar : public QWidget {
public:
    ToolBar(const QColor &color, int height, QWidget *parent = nullptr);

    QLabel *addLabel(const QString &text = {});
    QPushButton *addButton(char16_t glyph, const QString &text = {});
    void addWidget(QWidget *widget);
    void addStretch();

private:
    QHBoxLayout *m_layout;
};

/// Panel with a title and a close button.
class SidePanel : public QWidget {
    Q_OBJECT
public:
    explicit SidePanel(const char *titleKey, QWidget *parent = nullptr);
    virtual void retranslate();

signals:
    void closed();

protected:
    QVBoxLayout *content() const { return m_content; }

private:
    const char *m_titleKey;
    QLabel *m_title;
    QVBoxLayout *m_content;
};

/// Input, start button and output; used to test the scanner and the compiler.
class TestPanel : public SidePanel {
    Q_OBJECT
public:
    /// `html` adds the option to show the output as HTML.
    TestPanel(const char *titleKey, const char *runKey, bool html, QWidget *parent = nullptr);

    QString input() const;
    void setInput(const QString &text); ///< does not emit inputEdited()
    QString output() const { return m_text; }
    void setOutput(const QString &text);
    void retranslate() override;

signals:
    void run();
    void inputEdited();

private:
    void showOutput();

    const char *m_runKey;
    QString m_text;
    QLabel *m_inputLabel;
    CodeEditor *m_input;
    QPushButton *m_run;
    QLabel *m_outputLabel;
    QCheckBox *m_html = nullptr;
    QStackedWidget *m_pages;
    CodeEditor *m_output;
    QTextBrowser *m_browser;
};

class ParseTablePanel : public SidePanel {
    Q_OBJECT
public:
    explicit ParseTablePanel(QWidget *parent = nullptr);
    void setTable(const generator::ParseTable &table);

private:
    QTableWidget *m_table;
};

} // namespace flaci::gui
