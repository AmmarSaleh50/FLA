// Syntax diagram of BNF rules, used by the grammar editor and the compiler editor.
#pragma once
#include "core/grammar.h"

#include <QImage>
#include <QScrollArea>
#include <functional>
#include <memory>

class QPainter;

namespace flaci::gui {

/// Position in a list of rules. -1 means "not selected"; an element implies its alternative and rule.
struct RuleSelection {
    int rule = -1;
    int alternative = -1;
    int element = -1;
    bool operator==(const RuleSelection &) const = default;
};

/// Scrollable editor for rules: selection, inline renaming, drag & drop and a panel to add elements.
class RuleDiagram : public QScrollArea {
    Q_OBJECT
public:
    struct Options {
        /// Terminals are typed directly into the diagram (grammar editor) instead of being fixed tokens.
        bool editableTerminals = false;
        QString rulePrefix = QStringLiteral("rule"); ///< new rules are called rule1, rule2, …
        QString newTerminalKey = QStringLiteral("TDIAG.ADDTOKEN");
        QString newRuleKey = QStringLiteral("TDIAG.ADDRULE");
        /// Creates a terminal and returns its name; an empty name adds nothing.
        std::function<QString()> createTerminal;
    };

    explicit RuleDiagram(const Options &options, QWidget *parent = nullptr);
    ~RuleDiagram() override;

    const QList<Rule> &rules() const;
    /// Replaces the rules without emitting edited(). The selection is kept if it still exists.
    void setRules(const QList<Rule> &rules);
    /// Names offered by the "add element" panel besides the rules, e.g. the tokens and "EOF".
    void setTerminals(const QStringList &names);

    RuleSelection selection() const;
    void setSelection(const RuleSelection &selection);
    /// Rule and alternative as text "S -> a S b"; empty if no alternative is selected.
    QString selectedAlternativeText() const;

    // Editing. Everything below emits edited() if something changed.
    void setAction(const RuleSelection &alternative, const QString &action);
    QString addRule(); ///< appends a rule with one empty alternative, selects it and returns its name
    void addAlternative(int rule);
    void addElement(const RuleSelection &alternative, const Symbol &symbol);
    void removeSelected(); ///< the selected element, else the alternative, else the rule
    /// Renames a rule and all references to it.
    void renameRule(int rule, const QString &name);
    /// Renames or (with a null name) removes all uses of a terminal.
    void replaceTerminal(const QString &name, const QString &newName);
    /// Moves the item `from` (rule, alternative or element) in front of the position `to` of the same kind.
    void moveItem(const RuleSelection &from, const RuleSelection &to);

    void commitEditing(); ///< applies a name that is still being typed
    void showAddPanel(const QPoint &position); ///< in viewport coordinates
    void retranslate();

    /// Area of an item in coordinates of widget(); used to place helpers and by tests.
    QRectF rectOf(const RuleSelection &item) const;

    // Read only rendering, starting at the origin of the painter.
    static QSizeF sizeOf(const QList<Rule> &rules, bool editableTerminals = false);
    static void paintRules(QPainter &painter, const QList<Rule> &rules, bool editableTerminals = false);
    static QImage toImage(const QList<Rule> &rules, bool editableTerminals = false, qreal scale = 1);

signals:
    void selectionChanged(const flaci::gui::RuleSelection &selection);
    void edited(); ///< the user changed rules()

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    class Canvas;
    class AddPanel;
    struct Private;
    void changed(); ///< after a modification: new layout and edited()
    QString nextRuleName() const;
    std::unique_ptr<Private> d;
};

} // namespace flaci::gui
