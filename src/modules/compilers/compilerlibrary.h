// Predefined and stored compilers/interpreters used by the elements of T-diagrams.
#pragma once
#include "core/storage.h"

#include <QList>
#include <optional>

namespace flaci::tdiag {

struct Compiler {
    QString id;
    QString name;
    QString type; ///< "compiler" or "interpreter"
    QString inputLanguage;
    QString outputLanguage;
    QString generator = QStringLiteral("LALR");
    QString lastInput;
    QString code; ///< generated parser of records written by the FLACI server
    QString json; ///< definition, see generator/generator.h
    bool preset = false;

    bool isInterpreter() const { return type.compare(QLatin1String("interpreter"), Qt::CaseInsensitive) == 0; }
};

/// Definition with one empty rule, used for new compilers.
QString emptyDefinition();

class CompilerLibrary {
public:
    explicit CompilerLibrary(const ItemStore &store = ItemStore::compilers()) : m_store(store) {}

    static const QList<Compiler> &presets();
    std::optional<Compiler> find(const QString &id) const;
    /// Loads a compiler from the server; nothing if it does not exist. Throws Error without a connection.
    static std::optional<Compiler> fetch(const QString &id);
    /// Loads the current version of compilers of the account that are stored at the server.
    void refresh(const QStringList &ids);
    Compiler create(Compiler compiler); ///< stores a copy and assigns its id
    void update(const Compiler &compiler);

private:
    ItemStore m_store;
};

} // namespace flaci::tdiag
