// Conversion of compiler definitions: VCC2JISON (atocc.js) and VCC2LL1Parser (LL1parser.js).
#include "core/grammar.h"
#include "jison.h"

#include <QHash>
#include <QJsonArray>
#include <QRegularExpression>

namespace flaci::generator {

namespace {

const QString EofToken = QStringLiteral("EOF");
const QString IgnoreToken = QStringLiteral("IGNORE");

struct Definition {
    QList<Rule> rules;
    QList<LexRule> lex;
    QString globalCode;

    explicit Definition(const QJsonObject &object)
        : rules(Grammar::rulesFromJson(object.value(QLatin1String("bnf")).toArray())),
          lex(Grammar::lexFromJson(object.value(QLatin1String("lex")).toObject().value(QLatin1String("rules")).toArray())),
          globalCode(object.value(QLatin1String("globalCode")).toString())
    {
    }

    /// Unless the rules use EOF themselves, a new start rule reads the first rule up to the end.
    void addStartRule(const QString &name, const QString &action)
    {
        for (const Rule &rule : std::as_const(rules))
            for (const Alternative &alternative : rule.alternatives)
                if (alternative.symbols.contains(Symbol{EofToken, false}))
                    return;
        if (!rules.isEmpty())
            rules.prepend({name, {{{{rules.constFirst().name, true}, {EofToken, false}}, action}}});
    }
};

/// "$1 + $2 + …"
QString concatenation(qsizetype count)
{
    QStringList values;
    for (qsizetype i = 1; i <= count; ++i)
        values.append(QLatin1Char('$') + QString::number(i));
    return values.join(QLatin1String(" + "));
}

/// Text for use in a double quoted JavaScript string; the original only supports harmless names.
QString escaped(QString name)
{
    name.replace(QLatin1Char('\\'), QLatin1String("\\\\"));
    return name.replace(QLatin1Char('"'), QLatin1String("\\\""));
}

/// Writes the recursive descent parser.
class LL1Writer {
public:
    explicit LL1Writer(const Definition &definition) : m_definition(definition) {}

    QString write()
    {
        renameRules();
        line(0, "/* FLACI generated parser */\n");
        line(0, "var parser = new (function() {");
        if (!m_definition.globalCode.isEmpty()) {
            line(2, "/* global code */");
            line(2, m_definition.globalCode + QLatin1Char('\n'));
        }
        writeLexer();
        m_definition.addStartRule(QStringLiteral("___START___"), QStringLiteral("$$ = $1;"));
        writeParser();
        line(2, "/* parse: call to execute lexer and parser at once */");
        line(2, "this.parse = function(input){");
        line(4, "return this.parser(this.lexer(input));");
        line(2, "};");
        line(0, "});");
        line(0, "/* gloabl variable parser, use with parser.parse(\"input\") */\n");
        return m_code;
    }

private:
    void line(qsizetype indentation, const QString &text)
    {
        m_code += QString(indentation, QLatin1Char(' ')) + text + QLatin1Char('\n');
    }
    void line(qsizetype indentation, const char *text) { line(indentation, QString::fromUtf8(text)); }

    /// Rule names become function names.
    void renameRules()
    {
        static const QRegularExpression special(QStringLiteral("[^a-zA-Z0-9]"));
        QSet<QString> used;
        for (const Rule &rule : std::as_const(m_definition.rules))
            used.insert(rule.name);
        for (qsizetype i = 0; i < m_definition.rules.size(); ++i) {
            const QString old = m_definition.rules[i].name;
            if (!old.contains(special))
                continue;
            QString name;
            do {
                name = QString(old).remove(special) + QString::number(js::randomInt(100000) + 1);
            } while (used.contains(name));
            used.insert(name);
            for (Rule &rule : m_definition.rules) {
                if (rule.name == old)
                    rule.name = name;
                for (Alternative &alternative : rule.alternatives)
                    for (Symbol &symbol : alternative.symbols)
                        if (symbol.nonterminal && symbol.name == old)
                            symbol.name = name;
            }
        }
    }

    void writeLexer()
    {
        SyntaxCheck check;
        line(2, "/* lexer: translates input into token list */");
        line(2, "this.lexer = function (input){");
        line(4, "var tokenlist = [];");
        line(4, "while(input.length > 0){");
        for (const LexRule &rule : std::as_const(m_definition.lex)) {
            const QString source = QLatin1Char('(') + rule.expression + QLatin1Char(')');
            check.regExp(source);
            line(6, QLatin1String("// Token ") + QString(rule.name).replace(QLatin1Char('\n'), QLatin1Char(' ')));
            line(6, QLatin1String("var m = input.match(/") + regExpSource(source) + QLatin1String("/);"));
            // An empty match would never consume any input.
            line(6, check.matchesEmpty(source) ? "if(m && m.index === 0 && m[0].length > 0) {"
                                               : "if(m && m.index === 0) {");
            line(8, QLatin1String("tokenlist.push([\"") + escaped(rule.name)
                        + QLatin1String("\",input.substring(0,m[0].length)]);"));
            line(8, "input = input.substring(m[0].length);");
            line(8, "continue;");
            line(6, "}");
        }
        line(6, "// no matching Token ");
        line(6, "throw new Error(\"Error: No matching Token for \"+input.substring(0,20));");
        line(4, "}");
        line(4, "tokenlist.push([\"EOF\",\"\"]); // end of file ");
        line(4, "for(var ig=0; ig < tokenlist.length; ig++) if(tokenlist[ig][0] == \"IGNORE\") "
                "{tokenlist.splice(ig,1);ig--;}");
        line(4, "return tokenlist;");
        line(2, "}");
    }

    void writeParser()
    {
        line(2, "/* parser: parses a token list */");
        line(2, "this.parser = function(tokenlist){");
        for (const Rule &rule : std::as_const(m_definition.rules))
            writeRule(rule);
        line(4, QLatin1String("return rule_") + m_definition.rules.constFirst().name
                    + QLatin1String("(); // start parsing with first rule "));
        line(2, "};");
    }

    void writeRule(const Rule &rule)
    {
        qsizetype longest = 0;
        bool epsilon = false;
        for (const Alternative &alternative : rule.alternatives) {
            longest = std::max(longest, alternative.symbols.size());
            epsilon = epsilon || alternative.symbols.isEmpty();
        }
        line(4, QLatin1String("function rule_") + rule.name + QLatin1String(" (){"));
        QString variables = QStringLiteral("var $$ = \"\"");
        for (qsizetype i = 1; i <= longest; ++i)
            variables += QStringLiteral(",$%1 = \"\"").arg(i);
        line(6, variables + QLatin1Char(';'));
        for (const Alternative &alternative : rule.alternatives)
            writeAlternative(alternative);
        if (epsilon)
            line(6, "return \"ɛ-case\"; // Epsilon  ");
        else
            line(6, "return false; // no match for this rule found ");
        line(4, "}");
    }

    void writeAlternative(const Alternative &alternative)
    {
        const qsizetype count = alternative.symbols.size();
        for (qsizetype i = 0; i < count; ++i) {
            const Symbol &symbol = alternative.symbols[i];
            const QString value = QLatin1Char('$') + QString::number(i + 1);
            if (symbol.nonterminal) {
                line(6 + i, QLatin1String("if(") + value + QLatin1String(" = rule_") + symbol.name + QLatin1String("()) {"));
                line(8 + i, QLatin1String("if(") + value + QStringLiteral(" == \"ɛ-case\") ") + value
                                + QLatin1String(" = \"\"; "));
            } else {
                line(6 + i, QLatin1String("if(tokenlist[0][0] == \"") + escaped(symbol.name) + QLatin1String("\") {"));
                line(8 + i, value + QLatin1String(" = tokenlist[0][1]; // assign token value "));
                line(8 + i, "tokenlist.splice(0,1); // delete first token from list ");
            }
        }
        if (count > 0) {
            line(7 + count, alternative.action.isEmpty()
                                ? QLatin1String("$$ = ") + concatenation(count) + QLatin1Char(';')
                                : alternative.action);
            line(7 + count, "return $$;");
        }
        for (qsizetype i = count - 1; i >= 0; --i)
            line(6 + i, "}");
    }

    Definition m_definition;
    QString m_code;
};

} // namespace

JisonGrammar toJison(const QJsonObject &object)
{
    Definition definition(object);
    JisonGrammar result;
    result.globalCode = definition.globalCode;
    result.actionInclude = QStringLiteral("if(!this.$) this.$ = \"\";\n");

    for (const LexRule &rule : std::as_const(definition.lex)) {
        QString name = rule.name;
        result.tokenNames.append(name);
        result.lexRules.append({QLatin1Char('(') + rule.expression + QLatin1Char(')'),
                                name == IgnoreToken ? QString()
                                                    : QLatin1String("return '")
                                        + name.replace(QLatin1Char('\''), QLatin1String("\\'")) + QLatin1String("';")});
    }
    result.lexRules.append({QStringLiteral("$"), QStringLiteral("return 'EOF';")});

    definition.addStartRule(QStringLiteral("___#START#___"), QStringLiteral("return $1;"));
    QStringList order;
    QHash<QString, JisonGrammar::Rule> rules;
    for (const Rule &rule : std::as_const(definition.rules)) {
        JisonGrammar::Rule converted{rule.name, {}};
        for (const Alternative &alternative : rule.alternatives) {
            QString handle;
            for (const Symbol &symbol : alternative.symbols)
                handle += (handle.isEmpty() ? QString() : QStringLiteral(" ")) + symbol.name;
            QString action = alternative.action;
            if (action.trimmed().isEmpty())
                action = QLatin1String("$$ = ")
                    + (alternative.symbols.isEmpty() ? QStringLiteral("''") : concatenation(alternative.symbols.size()))
                    + QLatin1Char(';');
            converted.alternatives.append({handle, action});
        }
        order.append(rule.name);
        rules.insert(rule.name, converted);
    }
    for (const QString &name : js::objectKeyOrder(order))
        result.rules.append(rules.value(name));
    return result;
}

Result generateLALR(const QJsonObject &definition) { return generate(toJison(definition)); }

QString generateLL1(const QJsonObject &object)
{
    const Definition definition(object);
    Grammar grammar;
    grammar.rules = definition.rules;
    grammar.lex = definition.lex;
    if (definition.rules.isEmpty() || !isLL1(grammar))
        throw Error(QStringLiteral("Grammar is not LL1!"));
    return LL1Writer(definition).write();
}

} // namespace flaci::generator
