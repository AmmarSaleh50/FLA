// T-diagram: elements, docking, selection, copying and undo history. Independent of the GUI.
#pragma once
#include "compilerlibrary.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <optional>

namespace flaci::tdiag {

inline constexpr int GridSize = 50;

enum class ElementType { Compiler, Interpreter, Program, Io, Comment };

/// Building block of a diagram. A null string means that the JSON object has no such property.
struct Element {
    int id = 0;
    ElementType type = ElementType::Program;
    double x = 0;
    double y = 0;
    int zIndex = 0; ///< not saved

    QString name;
    QString input;     ///< input language (compiler, interpreter)
    QString output;    ///< output language (compiler)
    QString written;   ///< implementation language; "JS" is executable, "TDL" a definition
    QString generator; ///< "LALR" or "LL1"
    QString source;    ///< id of the compiler, see CompilerLibrary
    QString code;
    QString fromURL;   ///< programs can be loaded from the web before running
    std::optional<bool> preset;

    // ids of the connected elements, 0 if there is none
    int dockedTop = 0;
    int dockedLeft = 0;
    int dockedRight = 0;
    int dockedBottom = 0;
    int dockedBottomLeft = 0;
    int dockedBottomRight = 0;

    QJsonObject extra; ///< unknown properties, kept when saving

    bool isPreset() const { return preset.value_or(false); }
    bool isTranslator() const { return type == ElementType::Compiler || type == ElementType::Interpreter; }
    bool isExecutable() const { return written == QLatin1String("JS"); }
    /// False for elements without any content; they are drawn dashed.
    bool isCodeDefined() const;

    static Element fromJson(const QJsonObject &object);
    /// Generated code is left out because it is created again by running the diagram.
    QJsonObject toJson() const;
};

/// Choice of the source selection dialog.
QString compilerAddress(const QString &compilerId, const QString &diagramGuid);

struct SourceChoice {
    enum Kind { Keep, New, NewFromGrammar, Existing, Import };
    Kind kind = Keep;
    QString compilerId; ///< Existing
    Item grammar;       ///< NewFromGrammar
    QString address;    ///< Import: https://flaci.com/c<id>g<GUID of the diagram>.js
};

class Diagram {
public:
    explicit Diagram(CompilerLibrary &library) : m_library(library) {}

    // --- content ---
    void load(const QString &json); ///< throws Error; adds an undo step
    QString toJson() const;
    QJsonArray toJsonArray() const;
    const QList<Element> &elements() const { return m_elements; }
    Element *find(int id);
    const Element *find(int id) const;
    CompilerLibrary &library() const { return m_library; }

    // --- layout ---
    void refresh(); ///< moves elements to the visible area and connects them
    void moveIntoView();
    void reconnectElements();

    // --- editing ---
    int add(Element element);
    /// Element with the default texts for `type`; it adapts to its neighbours until endNewElement().
    int beginNewElement(ElementType type, double x, double y);
    void moveNewElement(double x, double y);
    void cancelNewElement();
    void endNewElement() { m_newElement = 0; }
    int newElement() const { return m_newElement; }
    void setNewElement(int id) { m_newElement = id; }
    void remove(int id);
    void removeSelected();
    int copy(int id);
    void copySelected();
    /// Transfers name, languages and generator of an element to its compiler.
    void updateCompiler(int id);
    /// Takes over the generator chosen in the compiler editor.
    void setGenerator(const QString &compilerId, const QString &generator);
    /// Compiler of the element; creates one if it does not exist yet.
    std::optional<Compiler> openCompiler(int id);
    void chooseSource(int id, const SourceChoice &choice);
    /// Compilers offered for an element: the predefined ones and those used in this diagram.
    QList<Compiler> selectableCompilers(ElementType type) const;

    // --- selection ---
    const QList<int> &selection() const { return m_selection; }
    bool isSelected(int id) const { return m_selection.contains(id); }
    /// Selects one element, or everything connected with it if it is the only selected one.
    void select(int id);
    void clearSelection() { m_selection.clear(); }

    // --- history ---
    bool addUndoStep(); ///< false if nothing has changed
    bool canUndo() const { return m_historyIndex > 0; }
    bool canRedo() const { return m_historyIndex < m_history.size() - 1; }
    /// Content at the current position of the history.
    QString currentState() const { return m_history.value(m_historyIndex); }
    void undo();
    void redo();

private:
    void bringToFront(Element &element, int add = 0);
    void restore(const QString &json);
    void parse(const QString &json);
    void connectPrograms();
    void connectTranslators();
    void connectInterpreterTops();
    void connectIo();
    void adjustPrograms(Element &program);
    void adjustTranslators(Element &compiler);
    bool hasType(int id, ElementType type) const;

    CompilerLibrary &m_library;
    QList<Element> m_elements;
    QList<int> m_selection;
    int m_newElement = 0;
    int m_compilerIndex = 0;
    int m_interpreterIndex = 0;
    QStringList m_history;
    qsizetype m_historyIndex = 0;
};

} // namespace flaci::tdiag
