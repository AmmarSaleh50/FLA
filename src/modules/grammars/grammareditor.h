// Editor of one grammar: text or syntax diagram, derivation tree and list of sentential forms.
#pragma once
#include "grammardocument.h"
#include "gui/documentmodule.h"

class QComboBox;
class QLineEdit;
class QMenu;
class QSplitter;
class QStackedWidget;
class QTextBrowser;

namespace flaci::gui {

class GrammarTextEdit;
class RuleDiagram;
class TreeView;

class GrammarEditor : public DocumentEditor {
    Q_OBJECT
public:
    GrammarEditor(const Item &item, const ItemStore &store, QWidget *parent = nullptr);

    void save() override;
    void retranslate() override;

    const grammars::GrammarDocument &document() const { return m_document; }
    bool isTextMode() const;

public slots:
    void setTextMode(bool textMode);
    void undo();
    void redo();
    void renameNonterminal();
    void showFullGrammar();
    void derive(bool silent = false);
    void nextStep();
    void toggleDirection();
    void setDerivationListVisible(bool visible);
    void createRandomWord();

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    QWidget *createToolBar();
    QWidget *createTextPage();
    QWidget *createTreePanel();
    QWidget *createListPanel();
    void fillCheckMenu();
    void fillTransformMenu();
    void fillConvertMenu();
    void fillLastWordsMenu();
    /// Menu entry with a button that explains it.
    void addHelpedAction(QMenu *menu, const QString &key, const std::function<void()> &action);

    bool requireValidGrammar(); ///< shows a hint and returns false while the text has errors
    void applyText(const QString &text); ///< new text from outside the current view, with undo step
    void textEdited();
    void diagramEdited();
    void contentChanged(); ///< updates everything that depends on the grammar and schedules saving
    void showContent();
    void showStatus();
    void showDerivation();
    void setPanelVisible(QWidget *panel, bool visible);
    void setWord(const QString &word);

    void checkLL1();
    void checkRegular();
    void transform(QString (*function)(const QString &));
    /// Right linear version of the grammar; empty after an error message.
    QString regularGrammar();
    void convertToRegex();
    void convertToAutomaton(const QString &name, AutomatonType type, const std::function<Automaton()> &convert);
    void exportSyntaxImage();
    void exportTreeImage();

    grammars::GrammarDocument m_document;
    QTimer *m_saveTimer;
    bool m_modified = false;
    bool m_updating = false; ///< the views are being filled, not edited

    QLabel *m_grammarLabel;
    QToolButton *m_undoButton;
    QToolButton *m_redoButton;
    QToolButton *m_modeButton;
    QToolButton *m_renameButton;
    QToolButton *m_fullButton;
    QToolButton *m_checkButton;
    QToolButton *m_transformButton;
    QToolButton *m_convertButton;
    QLabel *m_deriveLabel;
    QToolButton *m_randomButton;
    QLineEdit *m_wordEdit;
    QToolButton *m_lastWordsButton;
    QToolButton *m_runButton;
    QToolButton *m_stepButton;
    QToolButton *m_directionButton;
    QToolButton *m_listButton;

    QSplitter *m_splitter;
    QStackedWidget *m_views;
    GrammarTextEdit *m_textEdit;
    QLabel *m_statusIcon;
    QLabel *m_status;
    QTextBrowser *m_help;
    RuleDiagram *m_diagram;
    QWidget *m_treePanel;
    QComboBox *m_treeSelect;
    TreeView *m_treeView;
    QWidget *m_listPanel;
    QLabel *m_listTitle;
    QTextBrowser *m_list;
};

/// Definition G = (N, T, P, s) with coloured symbols.
QString fullGrammarHtml(const Grammar &grammar);

} // namespace flaci::gui
