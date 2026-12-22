// Native LALR(1) generator with the state numbering, conflict handling and output format of Jison.
#pragma once
#include "generator.h"

#include <QList>
#include <QPair>

namespace flaci::generator {

/// Grammar in the notation of Jison, as produced by VCC2JISON.
struct JisonGrammar {
    struct Alternative {
        QString handle; ///< symbols separated by blanks
        QString action;
    };
    struct Rule {
        QString name;
        QList<Alternative> alternatives;
    };
    QList<Rule> rules; ///< in the enumeration order of a JavaScript object
    QList<QPair<QString, QString>> lexRules; ///< (expression, action)
    QStringList tokenNames;
    QString actionInclude;
    QString globalCode;
};

/// VCC2JISON of the original.
JisonGrammar toJison(const QJsonObject &definition);
/// Jison.Generator(grammar, {type: "lalr"}).generate({moduleType: "js", globalCode}).
Result generate(const JisonGrammar &grammar);

extern const char *const ParserRuntime; ///< "parseError: …, parse: …};" of the parser object
extern const char *const LexerRuntime;  ///< start of the lexer up to its action function

/// Text of `new RegExp(source)` between the slashes.
QString regExpSource(const QString &source);

/// Checks code and expressions with the JavaScript engine; throws Error("SyntaxError: …").
class SyntaxCheck {
public:
    SyntaxCheck();
    ~SyntaxCheck();
    void functionBody(const QString &body);
    void regExp(const QString &source);
    bool matchesEmpty(const QString &source); ///< the expression can match the empty string

private:
    struct Private;
    std::unique_ptr<Private> d;
};

} // namespace flaci::generator
