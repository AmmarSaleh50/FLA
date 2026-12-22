// Interface between the application shell and its modules.
#pragma once
#include "core/storage.h"

#include <QObject>
#include <QString>
#include <QWidget>

namespace flaci::gui {

enum class ModuleId {
    Home,
    Languages,
    RegExp,
    Grammars,
    Automata,
    Compilers, ///< no part of this program, opens CompilersWebsite
};

inline const QString CompilersWebsite = QStringLiteral("https://craftinginterpreters.com/");

/// Lets a module open another one, e.g. to show a grammar created from an automaton.
class Navigator : public QObject {
    Q_OBJECT
public:
    static Navigator &instance();
    void open(ModuleId module, const QString &itemId = {}) { emit requested(module, itemId); }
signals:
    void requested(flaci::gui::ModuleId module, const QString &itemId);
};

class Module : public QWidget {
    Q_OBJECT
public:
    using QWidget::QWidget;
    virtual void activate() {}                      ///< the module becomes visible
    virtual void openItem(const QString &) {}       ///< opens a stored item in a tab
    virtual bool importFile(const QString &) { return false; } ///< opens a JSON file; false if unsupported
    virtual void saveAll() {}                       ///< before the application quits
    virtual void retranslate() {}                   ///< the language changed
};

// Implemented by the modules. Modules missing from FLACI_MODULES are replaced by a placeholder.
Module *createLanguagesModule(QWidget *parent);
Module *createRegExpModule(QWidget *parent);
Module *createGrammarsModule(QWidget *parent);
Module *createAutomataModule(QWidget *parent);

} // namespace flaci::gui
