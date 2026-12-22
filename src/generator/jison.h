// Native LALR(1) generator with the state numbering, conflict handling and output format of Jison.
#pragma once
#include "generator.h"

#include <QList>
#include <QPair>
#include <functional>

namespace flaci::generator {

class NativeParser;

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

extern const char *const FastRuntime; ///< functions the result of withFastRuntime() needs
/// Code of a generated parser with the same behaviour, but linear run time; other code is returned unchanged.
/// `add` keeps the part of the parser that is calculated in C++ and returns a number for it; without `add` the scanner of
/// the parser is complete, so the caller can use it.
QString withFastRuntime(const QString &code, const std::function<int(const NativeParser &)> &add);
/// Which characters below 128 a match of a scanner rule can start with, as 128 times "0" or "1". Empty if the rule
/// cannot be applied within the text, e.g. because it looks at the characters before.
QString firstCharacters(const QString &source);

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
