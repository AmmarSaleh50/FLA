#include "atocc.h"
#include "core/i18n.h"
#include "core/js.h"

#include <QHash>
#include <QXmlStreamReader>

namespace flaci::automata {

namespace {

QString withoutEpsilon(const QString &symbol)
{
    return symbol == QLatin1String("EPSILON") ? QString() : symbol;
}

QStringList characters(const QString &text)
{
    QStringList result;
    for (char32_t c : text.toUcs4())
        result.append(QString::fromUcs4(&c, 1));
    return result;
}

class Reader {
public:
    explicit Reader(const QByteArray &data) : m_xml(data) {}

    AtoccAutomaton read()
    {
        while (!m_xml.atEnd()) {
            m_xml.readNext();
            if (m_xml.isStartElement()) {
                m_path.append(m_xml.name().toString());
                startElement(m_path.last());
            } else if (m_xml.isEndElement()) {
                m_path.removeLast();
            }
        }
        if (m_xml.hasError())
            throw Error(T("ERRORS.FILEREADERROR"));
        return finish();
    }

private:
    QString attribute(const char *name) const { return m_xml.attributes().value(QLatin1String(name)).toString(); }
    bool inside(const char *element) const { return m_path.contains(QLatin1String(element)); }

    void startElement(const QString &name)
    {
        Automaton &a = m_result.automaton;
        if (name == QLatin1String("TYPE")) {
            m_typeName = attribute("value");
        } else if (name == QLatin1String("ITEM")) {
            if (inside("ALPHABET"))
                a.alphabet.append(attribute("value"));
            else if (inside("STACKALPHABET") || inside("TAPEALPHABET"))
                a.stackAlphabet.append(attribute("value"));
        } else if (name == QLatin1String("INITIALSTATE")) {
            m_startState = attribute("value");
        } else if (name == QLatin1String("STACKINITIALCHAR") || name == QLatin1String("TAPEINITIALCHAR")) {
            m_initialSymbol = attribute("value");
        } else if (name == QLatin1String("STATE")) {
            State state;
            state.id = int(a.states.size()) + 1;
            state.name = attribute("name");
            state.final = attribute("finalstate") == QLatin1String("true");
            state.output = attribute("output");
            a.states.append(state);
        } else if (name == QLatin1String("TRANSITION") && inside("STATE")) {
            Transition transition;
            transition.source = a.states.last().id;
            a.states.last().transitions.append(transition);
            m_targets.append(attribute("target"));
        } else if (name == QLatin1String("LABEL") && inside("TRANSITION") && inside("STATE")) {
            m_labels.append(LabelSource{a.states.last().id, int(a.states.last().transitions.size()) - 1, {}});
            for (const QXmlStreamAttribute &attribute : m_xml.attributes())
                m_labels.last().attributes.insert(attribute.name().toString(), attribute.value().toString());
        } else if (name == QLatin1String("INPUT") && inside("SIMULATIONINPUT") && inside("LAYOUT")) {
            m_inputs.append(attribute("value"));
        }
    }

    AtoccAutomaton finish()
    {
        Automaton &a = m_result.automaton;
        m_result.type = typeFromName(m_typeName);
        if (typeName(m_result.type) != m_typeName)
            throw Error(T("ERRORS.AUTOMATONTYPENOTSUPPORTED"));
        if (!m_initialSymbol.isEmpty()) { // the first symbol is the initial one
            a.stackAlphabet.removeOne(m_initialSymbol);
            a.stackAlphabet.prepend(m_initialSymbol);
        }
        for (const LabelSource &source : std::as_const(m_labels))
            a.stateById(source.state)->transitions[source.transition].labels.append(label(source.attributes));
        qsizetype next = 0;
        for (State &state : a.states) {
            state.start = state.name == m_startState;
            if (m_result.type != AutomatonType::MOORE)
                state.output.clear();
            for (Transition &transition : state.transitions)
                transition.target = idOf(m_targets[next++]);
        }
        const bool singleCharacters = std::all_of(a.alphabet.cbegin(), a.alphabet.cend(),
                                                  [](const QString &symbol) { return symbol.size() <= 1; });
        if (singleCharacters)
            for (const QString &input : std::as_const(m_inputs))
                a.lastInputs.append(characters(input));
        return m_result;
    }

    int idOf(const QString &name) const
    {
        for (const State &state : m_result.automaton.states)
            if (state.name == name)
                return state.id;
        throw Error(T("ERRORS.FILEREADERROR"));
    }

    Label label(const QHash<QString, QString> &attributes) const
    {
        const auto value = [&attributes](const char *name) {
            return attributes.value(QLatin1String(name));
        };
        const QString read = withoutEpsilon(value("read"));
        switch (m_result.type) {
        case AutomatonType::MEALY: return Label::mealy(value("read"), value("output"));
        case AutomatonType::DKA:
        case AutomatonType::NKA:
            return Label::stack(value("topofstack"), read, characters(withoutEpsilon(value("write"))));
        case AutomatonType::TM: {
            const QString direction = value("direction");
            const bool named = direction == QLatin1String("LEFT") || direction == QLatin1String("RIGHT")
                || direction == QLatin1String("NONE");
            return Label::tape(read, value("write"), named ? direction.left(1) : direction);
        }
        default: return Label::plain(read);
        }
    }

    struct LabelSource {
        int state;
        int transition;
        QHash<QString, QString> attributes;
    };

    QXmlStreamReader m_xml;
    QStringList m_path;
    AtoccAutomaton m_result;
    QString m_typeName;
    QString m_startState;
    QString m_initialSymbol;
    QStringList m_targets; ///< names of the target states in document order
    QStringList m_inputs;
    QList<LabelSource> m_labels; ///< converted when the type is known
};

} // namespace

bool isAtoccFile(const QByteArray &data) { return data.startsWith("<?xml version=\"1.0\""); }

AtoccAutomaton parseAtocc(const QByteArray &data) { return Reader(data).read(); }

} // namespace flaci::automata
