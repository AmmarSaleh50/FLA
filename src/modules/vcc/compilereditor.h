// Editor for compiler definitions (tokens, rules, S-attributes), opened from T-diagrams.
#pragma once
#include <QJsonObject>
#include <QString>
#include <QWidget>
#include <memory>

namespace flaci::gui {

struct CompilerDefinition {
    QString id;
    QString name;
    QString inputLanguage;
    QString outputLanguage;
    QString generator = QStringLiteral("LALR"); ///< "LALR" or "LL1"
    QString lastInput;                          ///< text of the compiler test
    QJsonObject grammar;                        ///< see generator/generator.h
    bool preset = false;                        ///< predefined compilers are read only
};

class CompilerEditor : public QWidget {
    Q_OBJECT
public:
    explicit CompilerEditor(const CompilerDefinition &definition, QWidget *parent = nullptr);
    ~CompilerEditor() override;

    CompilerDefinition definition() const;
    void saveNow();     ///< emits changed() at once if a delayed save is pending
    void retranslate();

signals:
    void changed();        ///< definition() was modified and should be stored (debounced)
    void closeRequested();

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    struct Private;
    std::unique_ptr<Private> d;
};

} // namespace flaci::gui
