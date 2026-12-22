#include "diagram.h"
#include "core/i18n.h"
#include "core/js.h"

#include <QJsonDocument>
#include <QRegularExpression>

namespace flaci::tdiag {

namespace {

constexpr int MaxHistory = 50;
const QString TDL = QStringLiteral("TDL");

const QList<std::pair<ElementType, QString>> &typeNames()
{
    static const QList<std::pair<ElementType, QString>> names{
        {ElementType::Compiler, QStringLiteral("compiler")},
        {ElementType::Interpreter, QStringLiteral("interpreter")},
        {ElementType::Program, QStringLiteral("program")},
        {ElementType::Io, QStringLiteral("ea")},
        {ElementType::Comment, QStringLiteral("comment")}};
    return names;
}

struct TextField {
    const char *key;
    QString Element::*member;
};
constexpr TextField TextFields[] = {
    {"name", &Element::name},           {"input", &Element::input},   {"output", &Element::output},
    {"written", &Element::written},     {"generator", &Element::generator}, {"source", &Element::source},
    {"code", &Element::code},           {"fromURL", &Element::fromURL}};

struct DockField {
    const char *key;
    int Element::*member;
};
constexpr DockField DockFields[] = {
    {"dockedTop", &Element::dockedTop},
    {"dockedLeft", &Element::dockedLeft},
    {"dockedRight", &Element::dockedRight},
    {"dockedBottom", &Element::dockedBottom},
    {"dockedBottomLeft", &Element::dockedBottomLeft},
    {"dockedBottomRight", &Element::dockedBottomRight}};

/// True if `e` lies `dx`, `dy` grid cells away from `origin`.
bool at(const Element &e, const Element &origin, int dx, int dy)
{
    return e.x == origin.x + dx * GridSize && e.y == origin.y + dy * GridSize;
}

} // namespace

// --- Element -------------------------------------------------------------------------------------

bool Element::isCodeDefined() const
{
    if (isTranslator() && isExecutable() && !isPreset() && code.isEmpty())
        return false;
    return !source.isEmpty() || !code.isEmpty();
}

Element Element::fromJson(const QJsonObject &object)
{
    Element element;
    element.extra = object;
    const auto take = [&element](const char *key) { return element.extra.take(QLatin1String(key)); };

    const QString typeName = take("type").toString();
    bool known = false;
    for (const auto &[type, name] : typeNames()) {
        if (name == typeName) {
            element.type = type;
            known = true;
        }
    }
    if (!known)
        throw Error(T("ERRORS.NOVALIDDIAGRAMFILE"));
    element.id = take("id").toVariant().toInt();
    element.x = take("x").toDouble();
    element.y = take("y").toDouble();
    for (const TextField &field : TextFields) {
        const QJsonValue value = take(field.key);
        if (value.isUndefined() || value.isNull())
            continue;
        const QString text = value.toVariant().toString();
        element.*field.member = text.isNull() ? QStringLiteral("") : text;
    }
    if (const QJsonValue preset = take("preset"); !preset.isUndefined())
        element.preset = preset.toVariant().toBool();
    for (const DockField &field : DockFields)
        element.*field.member = take(field.key).toVariant().toInt();
    // temporary data of the original editor
    for (const char *key : {"startX", "startY", "zIndex"})
        take(key);
    return element;
}

QJsonObject Element::toJson() const
{
    QJsonObject object = extra;
    for (const auto &[candidate, name] : typeNames())
        if (candidate == type)
            object.insert(QLatin1String("type"), name);
    object.insert(QLatin1String("id"), id);
    object.insert(QLatin1String("x"), x);
    object.insert(QLatin1String("y"), y);
    for (const TextField &field : TextFields)
        if (const QString &text = this->*field.member; !text.isNull())
            object.insert(QLatin1String(field.key), text);
    if (preset)
        object.insert(QLatin1String("preset"), *preset);
    for (const DockField &field : DockFields) {
        const int docked = this->*field.member;
        object.insert(QLatin1String(field.key), docked ? QJsonValue(docked) : QJsonValue());
    }
    const bool generated = (isTranslator() && (dockedBottomLeft || written == TDL))
        || (type == ElementType::Program && dockedBottomLeft) || (type == ElementType::Io && dockedLeft);
    if (generated)
        object.insert(QLatin1String("code"), QString());
    return object;
}

// --- content -------------------------------------------------------------------------------------

void Diagram::parse(const QString &json)
{
    const QJsonDocument document = QJsonDocument::fromJson(json.toUtf8());
    if (!document.isArray())
        throw Error(T("ERRORS.NOVALIDDIAGRAMFILE"));
    QList<Element> elements;
    for (const QJsonValue &value : document.array())
        elements.append(Element::fromJson(value.toObject()));
    m_elements = elements;
    for (Element &element : m_elements)
        if (!element.source.isEmpty() && !m_library.find(element.source))
            element.source = QStringLiteral(""); // the compiler was deleted
    refresh();
}

void Diagram::load(const QString &json)
{
    parse(json);
    addUndoStep();
}

QJsonArray Diagram::toJsonArray() const
{
    QJsonArray array;
    for (const Element &element : m_elements)
        array.append(element.toJson());
    return array;
}

QString Diagram::toJson() const
{
    return QString::fromUtf8(QJsonDocument(toJsonArray()).toJson(QJsonDocument::Compact));
}

Element *Diagram::find(int id)
{
    for (Element &element : m_elements)
        if (element.id == id)
            return &element;
    return nullptr;
}

const Element *Diagram::find(int id) const { return const_cast<Diagram *>(this)->find(id); }

bool Diagram::hasType(int id, ElementType type) const
{
    const Element *element = id ? find(id) : nullptr;
    return element && element->type == type;
}

// --- layout --------------------------------------------------------------------------------------

void Diagram::refresh()
{
    moveIntoView();
    // connecting may change languages, which can make further connections possible
    reconnectElements();
    reconnectElements();
}

void Diagram::moveIntoView()
{
    for (Element &element : m_elements) {
        element.x = std::max(0.0, element.x);
        element.y = std::max(0.0, element.y);
    }
}

void Diagram::reconnectElements()
{
    for (Element &element : m_elements)
        for (const DockField &field : DockFields)
            element.*field.member = 0;
    connectPrograms();
    connectTranslators();
    connectInterpreterTops();
    connectIo();
    // resolve combinations that make no sense and adopt the languages of the neighbours
    for (Element &element : m_elements) {
        if (element.type == ElementType::Program)
            adjustPrograms(element);
        else if (element.type == ElementType::Compiler)
            adjustTranslators(element);
    }
}

void Diagram::connectPrograms()
{
    for (Element &e : m_elements) {
        if (e.type != ElementType::Program)
            continue;
        const bool isNew = e.id == m_newElement;
        for (auto it = m_elements.rbegin(); it != m_elements.rend(); ++it) {
            Element &e2 = *it;
            if (e2.type != ElementType::Compiler)
                continue;
            const bool isNew2 = e2.id == m_newElement;
            const bool isOutput = at(e2, e, -3, 1) && !e2.output.isEmpty() && e2.isExecutable();
            const bool isInput = at(e2, e, 1, 1);
            if (isOutput && (e2.output == e.written || isNew) && !e.dockedBottomLeft) {
                e2.dockedRight = e.id;
                e.dockedBottomLeft = e2.id;
            }
            if (isInput && (e2.input == e.written || isNew) && !e.dockedBottomRight) {
                e2.dockedLeft = e.id;
                e.dockedBottomRight = e2.id;
            }
            if (isOutput && (e2.output == e.written || isNew2) && !e.dockedBottomRight) {
                e2.dockedRight = e.id;
                e.dockedBottomLeft = e2.id;
            }
            if (isInput && (e2.input == e.written || isNew2) && !e.dockedBottomRight && !e.dockedBottomLeft) {
                e2.dockedLeft = e.id;
                e.dockedBottomRight = e2.id;
            }
        }
    }
}

void Diagram::connectTranslators()
{
    for (Element &e : m_elements) {
        if (e.type != ElementType::Compiler)
            continue;
        for (Element &e2 : m_elements) {
            if (!e2.isTranslator())
                continue;
            const bool isCompiler = e2.type == ElementType::Compiler;
            const bool isNew2 = e2.id == m_newElement;
            if ((isCompiler ? at(e2, e, -2, -1) : at(e2, e, -1, -2)) && (e2.written == e.input || isNew2)) {
                e2.dockedBottomRight = e.id;
                e.dockedLeft = e2.id;
            }
            if ((isCompiler ? at(e2, e, 2, -1) : at(e2, e, 3, -2)) && !e.output.isEmpty()
                && (e2.written == e.output || isNew2)) {
                e2.dockedBottomLeft = e.id;
                e.dockedRight = e2.id;
            }
        }
    }
}

void Diagram::connectInterpreterTops()
{
    for (Element &e : m_elements) {
        if (e.type != ElementType::Interpreter)
            continue;
        for (Element &e2 : m_elements) {
            if (e2.isExecutable())
                continue;
            const bool above = (e2.type == ElementType::Program && at(e2, e, 0, -2))
                || (e2.type == ElementType::Compiler && at(e2, e, -1, -2))
                || (e2.type == ElementType::Interpreter && at(e2, e, 0, -3));
            if (above && (e2.written == e.input || e2.id == m_newElement)) {
                e2.written = e.input;
                e2.dockedBottom = e.id;
                e.dockedTop = e2.id;
            }
        }
    }
}

void Diagram::connectIo()
{
    for (Element &e : m_elements) {
        if (e.type != ElementType::Io)
            continue;
        for (Element &e2 : m_elements) {
            if (e2.type != ElementType::Program || !(e2.dockedBottom || e2.isExecutable()))
                continue;
            // the text is "E/A" or "I/O"
            if (at(e2, e, 1, 0)) {
                e2.dockedLeft = e.id;
                e.dockedRight = e2.id;
                if (e.id == m_newElement)
                    e.name = T("TDIAG.IOBLOCK").mid(0, 1);
            }
            if (at(e2, e, -1, 0)) {
                e2.dockedRight = e.id;
                e.dockedLeft = e2.id;
                if (e.id == m_newElement)
                    e.name = T("TDIAG.IOBLOCK").mid(2, 1);
            }
        }
    }
}

void Diagram::adjustPrograms(Element &e)
{
    const bool isNew = e.id == m_newElement;
    for (auto it = m_elements.rbegin(); it != m_elements.rend(); ++it) {
        Element &e2 = *it;
        if (e2.type != ElementType::Compiler)
            continue;
        const bool isNew2 = e2.id == m_newElement;
        const auto isOutput = [&] { return at(e2, e, -3, 1) && !e2.output.isEmpty() && e2.isExecutable(); };
        if (isOutput() && (e2.output == e.written || isNew)) {
            if (hasType(e2.dockedLeft, ElementType::Compiler)) {
                e2.dockedRight = 0;
                e.dockedBottomLeft = 0;
                continue;
            }
            e.written = e2.output;
            e2.dockedRight = e.id;
            e.dockedBottomLeft = e2.id;
        }
        if (at(e2, e, 1, 1) && (e2.input == e.written || isNew)) {
            if (hasType(e2.dockedRight, ElementType::Compiler)) {
                e2.dockedLeft = 0;
                e.dockedBottomRight = 0;
                continue;
            }
            e.written = e2.input;
            e2.dockedLeft = e.id;
            e.dockedBottomRight = e2.id;
        }
        if (isOutput() && (e2.output == e.written || isNew2)) {
            if (hasType(e2.dockedLeft, ElementType::Compiler)) {
                e2.dockedRight = 0;
                e.dockedBottomLeft = 0;
                continue;
            }
            if (hasType(e2.dockedLeft, ElementType::Program))
                e.name = find(e2.dockedLeft)->name;
            e2.output = e.written;
            e2.dockedRight = e.id;
            e.dockedBottomLeft = e2.id;
        }
    }
}

void Diagram::adjustTranslators(Element &e)
{
    for (Element &e2 : m_elements) {
        if (!e2.isTranslator())
            continue;
        const bool isCompiler = e2.type == ElementType::Compiler;
        const bool isNew2 = e2.id == m_newElement;
        // a compiler translates either programs, compilers or interpreters
        const ElementType other = isCompiler ? ElementType::Interpreter : ElementType::Compiler;
        if ((isCompiler ? at(e2, e, -2, -1) : at(e2, e, -1, -2)) && (e2.written == e.input || isNew2)) {
            if (hasType(e.dockedRight, ElementType::Program) || hasType(e.dockedRight, other)) {
                e2.dockedBottomRight = 0;
                e.dockedLeft = 0;
                continue;
            }
            e2.written = e.input;
            e2.dockedBottomRight = e.id;
            e.dockedLeft = e2.id;
        }
        if ((isCompiler ? at(e2, e, 2, -1) : at(e2, e, 3, -2) && !e.output.isEmpty())
            && (e2.written == e.output || isNew2)) {
            if (hasType(e.dockedLeft, ElementType::Program) || hasType(e.dockedLeft, other)) {
                e2.dockedBottomLeft = 0;
                e.dockedRight = 0;
                continue;
            }
            if (hasType(e.dockedLeft, e2.type)) {
                const Element source = *find(e.dockedLeft);
                e2.name = source.name;
                e2.source = source.source;
                e2.input = source.input;
                e2.output = source.output;
            }
            e2.written = e.output;
            e2.dockedBottomLeft = e.id;
            e.dockedRight = e2.id;
        }
    }
}

// --- editing -------------------------------------------------------------------------------------

int Diagram::add(Element element)
{
    int maxId = 0;
    for (const Element &existing : std::as_const(m_elements))
        maxId = std::max(maxId, existing.id);
    element.id = maxId + 1;
    m_elements.append(element);
    refresh();
    return element.id;
}

int Diagram::beginNewElement(ElementType type, double x, double y)
{
    Element element;
    element.type = type;
    element.x = x;
    element.y = y;
    element.source = QStringLiteral("");
    switch (type) {
    case ElementType::Compiler:
        element.input = QStringLiteral("L-In");
        element.output = QStringLiteral("L-Out");
        element.written = QStringLiteral("L");
        element.generator = QStringLiteral("LALR");
        element.name = QStringLiteral("Compiler %1").arg(m_compilerIndex++);
        break;
    case ElementType::Interpreter:
        element.input = QStringLiteral("In");
        element.output = QStringLiteral("");
        element.written = QStringLiteral("L");
        element.generator = QStringLiteral("LALR");
        element.name = QStringLiteral("Interpreter %1").arg(m_interpreterIndex++);
        break;
    case ElementType::Program:
        element.name = QStringLiteral("P");
        element.written = QStringLiteral("L");
        break;
    case ElementType::Io: element.name = T("TDIAG.IOBLOCK"); break;
    case ElementType::Comment: element.name = T("TDIAG.COMMENT"); break;
    }
    m_newElement = add(element);
    m_selection.clear();
    select(m_newElement);
    moveNewElement(x, y);
    return m_newElement;
}

void Diagram::moveNewElement(double x, double y)
{
    if (Element *element = find(m_newElement)) {
        element->x = x;
        element->y = y;
        refresh();
    }
}

void Diagram::cancelNewElement()
{
    if (m_newElement)
        remove(m_newElement);
    m_newElement = 0;
}

void Diagram::remove(int id)
{
    m_elements.removeIf([id](const Element &element) { return element.id == id; });
    m_selection.removeAll(id);
    refresh();
}

void Diagram::removeSelected()
{
    const QList<int> ids = m_selection;
    for (int id : ids)
        remove(id);
    addUndoStep();
}

int Diagram::copy(int id)
{
    const Element *original = find(id);
    if (!original)
        return 0;
    const Element e = *original;
    Element n;
    n.type = e.type;
    n.x = e.x + GridSize / 2;
    n.y = e.y + GridSize / 2;
    n.source = QStringLiteral("");
    n.name = e.name;
    n.code = e.type == ElementType::Comment ? QString() : e.code;
    if (e.isTranslator() || e.type == ElementType::Program)
        n.written = e.written;
    if (e.type == ElementType::Program)
        n.fromURL = e.fromURL;
    if (e.isTranslator()) {
        n.input = e.input;
        n.output = e.output;
        n.generator = e.generator;
        if (e.isPreset() || e.isExecutable()) {
            n.source = e.source;
            n.preset = e.preset;
        } else if (std::optional<Compiler> compiler = m_library.find(e.source)) {
            compiler->name += QLatin1Char(' ') + T("TDIAG.COPY");
            const Compiler created = m_library.create(*compiler);
            n.name = created.name;
            n.source = created.id;
        }
    }
    m_selection.clear();
    const int newId = add(n);
    select(newId);
    return newId;
}

void Diagram::copySelected()
{
    const QList<int> ids = m_selection;
    int last = 0;
    for (int id : ids)
        last = copy(id);
    if (const Element *element = find(last); element && element->type != ElementType::Comment)
        select(last); // the second time selects everything connected
    addUndoStep();
}

void Diagram::updateCompiler(int id)
{
    Element *element = find(id);
    if (!element || !element->isTranslator() || element->isPreset())
        return;
    if (element->written != TDL && !element->source.isEmpty()) {
        addUndoStep();
        element->source = QStringLiteral("");
    }
    std::optional<Compiler> compiler = m_library.find(element->source);
    if (!compiler || compiler->preset)
        return;
    const auto fields = [](const auto &c) { return QStringList{c.name, c.generator}; };
    if (fields(*compiler) == fields(*element) && compiler->inputLanguage == element->input
        && compiler->outputLanguage == element->output)
        return;
    compiler->name = element->name;
    compiler->inputLanguage = element->input;
    compiler->outputLanguage = element->output;
    if (!element->generator.isEmpty())
        compiler->generator = element->generator;
    m_library.update(*compiler);
}

void Diagram::setGenerator(const QString &compilerId, const QString &generator)
{
    bool changed = false;
    for (Element &element : m_elements) {
        if (element.source != compilerId || element.generator == generator)
            continue;
        element.generator = generator;
        changed = true;
    }
    if (changed)
        addUndoStep();
}

std::optional<Compiler> Diagram::openCompiler(int id)
{
    Element *element = find(id);
    if (!element || !element->isTranslator())
        return {};
    if (const std::optional<Compiler> existing = m_library.find(element->source))
        return existing;
    Compiler compiler;
    compiler.name = element->name;
    compiler.type =
        element->type == ElementType::Compiler ? QStringLiteral("compiler") : QStringLiteral("interpreter");
    compiler.inputLanguage = element->input;
    compiler.outputLanguage = element->output;
    if (!element->generator.isEmpty())
        compiler.generator = element->generator;
    compiler.json = emptyDefinition();
    compiler = m_library.create(compiler);
    element->source = compiler.id;
    addUndoStep();
    return compiler;
}

QString compilerAddress(const QString &compilerId, const QString &diagramGuid)
{
    return QStringLiteral("https://flaci.com/c%1g%2.js").arg(compilerId, diagramGuid);
}

void Diagram::chooseSource(int id, const SourceChoice &choice)
{
    std::optional<Compiler> imported;
    if (choice.kind == SourceChoice::Import) {
        static const QRegularExpression address(QStringLiteral(R"(^https?://(?:www\.)?flaci\.com/c([^g/]+)(?:g.*)?$)"));
        const QRegularExpressionMatch match = address.match(choice.address.trimmed());
        imported = match.hasMatch() ? CompilerLibrary::fetch(match.captured(1)) : std::nullopt;
        if (!imported)
            throw Error(T("TDIAG.COMPILERNOTFOUND"));
        const QString name = imported->name;
        imported->name += QLatin1Char(' ') + T("TDIAG.COPY");
        imported = m_library.create(*imported);
        imported->name = name;
    }
    Element *element = find(id);
    if (!element || !element->isTranslator() || choice.kind == SourceChoice::Keep)
        return;
    const bool isCompiler = element->type == ElementType::Compiler;
    if (choice.kind == SourceChoice::Existing || imported) {
        const std::optional<Compiler> compiler = imported ? imported : m_library.find(choice.compilerId);
        if (!compiler)
            return;
        element->input = compiler->inputLanguage;
        element->output = compiler->outputLanguage;
        element->generator = compiler->generator;
        element->name = compiler->name;
        element->preset = compiler->preset ? std::optional(true) : std::nullopt;
        element->written = compiler->preset ? QStringLiteral("JS") : TDL;
        element->source = compiler->id;
    } else {
        element->name = isCompiler ? QStringLiteral("Compiler") : QStringLiteral("Interpreter");
        element->input = QStringLiteral("L-in");
        element->output = isCompiler ? QStringLiteral("L-out") : QStringLiteral("");
        element->written = TDL;
        element->preset = false;
        element->source = QStringLiteral("");
    }
    if (choice.kind == SourceChoice::NewFromGrammar) {
        element->name += QLatin1Char(' ') + choice.grammar.name;
        element->generator = QStringLiteral("LALR");
        // the actions of the grammar belong to another context
        QJsonObject grammar = QJsonDocument::fromJson(choice.grammar.json.toUtf8()).object();
        QJsonArray rules = grammar.value(QLatin1String("bnf")).toArray();
        for (QJsonValueRef rule : rules) {
            QJsonObject object = rule.toObject();
            QJsonArray alternatives = object.value(QLatin1String("rhs")).toArray();
            for (QJsonValueRef alternative : alternatives)
                alternative = QJsonArray{alternative.toArray().at(0), QString()};
            object.insert(QLatin1String("rhs"), alternatives);
            rule = object;
        }
        grammar.insert(QLatin1String("bnf"), rules);
        Compiler compiler;
        compiler.name = element->name;
        compiler.type = isCompiler ? QStringLiteral("compiler") : QStringLiteral("interpreter");
        compiler.inputLanguage = element->input;
        compiler.outputLanguage = element->output;
        compiler.json = QString::fromUtf8(QJsonDocument(grammar).toJson(QJsonDocument::Compact));
        element->source = m_library.create(compiler).id;
    }
    element->code = QStringLiteral("");
    refresh();
    addUndoStep();
}

QList<Compiler> Diagram::selectableCompilers(ElementType type) const
{
    QList<Compiler> result;
    const bool interpreters = type == ElementType::Interpreter;
    for (const Compiler &preset : CompilerLibrary::presets())
        if (preset.isInterpreter() == interpreters)
            result.append(preset);
    for (const Element &element : m_elements) {
        if (element.type != type || element.source.isEmpty())
            continue;
        const bool listed = std::any_of(result.cbegin(), result.cend(),
                                        [&element](const Compiler &c) { return c.id == element.source; });
        if (const std::optional<Compiler> compiler = m_library.find(element.source); compiler && !listed)
            result.append(*compiler);
    }
    return result;
}

// --- selection -----------------------------------------------------------------------------------

void Diagram::bringToFront(Element &element, int add)
{
    const int position = std::min(element.zIndex, int(m_elements.size()));
    for (Element &other : m_elements)
        if (other.zIndex > position)
            --other.zIndex;
    element.zIndex = int(m_elements.size()) + add;
}

void Diagram::select(int id)
{
    Element *element = find(id);
    if (!element)
        return;
    if (m_selection != QList<int>{id}) {
        m_selection = {id};
        bringToFront(*element, 1);
        return;
    }
    if (element->type == ElementType::Comment) {
        m_selection.clear();
        for (const Element &other : std::as_const(m_elements))
            if (other.type == ElementType::Comment)
                m_selection.append(other.id);
    } else {
        const auto addNeighbours = [this](const Element &current, const auto &self) -> void {
            for (const DockField &field : DockFields) {
                const Element *docked = find(current.*field.member);
                if (docked && !isSelected(docked->id)) {
                    m_selection.append(docked->id);
                    self(*docked, self);
                }
            }
        };
        addNeighbours(*element, addNeighbours);
    }
    for (int selected : std::as_const(m_selection))
        bringToFront(*find(selected));
}

// --- history -------------------------------------------------------------------------------------

bool Diagram::addUndoStep()
{
    const QString state = toJson();
    if (!m_history.isEmpty() && state == m_history[m_historyIndex])
        return false;
    m_history = m_history.mid(0, m_historyIndex + 1);
    m_history.append(state);
    if (m_history.size() > MaxHistory)
        m_history = m_history.mid(m_history.size() - MaxHistory);
    m_historyIndex = m_history.size() - 1;
    return true;
}

void Diagram::undo()
{
    if (canUndo())
        restore(m_history[--m_historyIndex]);
}

void Diagram::redo()
{
    if (canRedo())
        restore(m_history[++m_historyIndex]);
}

void Diagram::restore(const QString &json)
{
    m_newElement = 0;
    m_selection.clear();
    parse(json);
}

} // namespace flaci::tdiag
