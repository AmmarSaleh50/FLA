// Compiler generator: LALR(1) (as Jison) and LL(1) parsers as JavaScript modules.
//
// A compiler definition is the JSON used by the original:
//   {"bnf":[{"name","rhs":[[[{"name","type":"nt"|"t"},…],"action"],…]}],
//    "lex":{"rules":[{"expression","name"},…]}, "globalCode":"…"}
#pragma once
#include "core/js.h"

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <memory>

namespace flaci::generator {

/// Table with the cells "s3" (shift), "r2" (reduce), "a" (accept) or the next state.
struct ParseTable {
    QStringList terminals;
    QStringList nonterminals;
    QList<QStringList> rows; ///< by state; cells of the terminals, then of the nonterminals
};

struct Result {
    QString code;           ///< JavaScript module defining `parser` (contains "Jison generated parser")
    QString log;            ///< messages printed while building (conflicts, resolutions)
    int conflicts = 0;
    ParseTable parseTable;
    QString parseTableHtml; ///< table as shown by the compiler editor (atocc.js: lrTable)
};

/// VCC2JISON + Jison.Generator(type "lalr").generate(); throws Error if the definition is invalid.
Result generateLALR(const QJsonObject &definition);
/// VCC2LL1Parser; throws Error("Grammar is not LL1!") if not applicable.
QString generateLL1(const QJsonObject &definition);

/// JavaScript engine for user code with the shims it may rely on ($.trim, console.log, btoa, …).
struct ScriptFile {
    QString name;
    QByteArray data;
};

class ScriptRunner {
public:
    ScriptRunner();
    ~ScriptRunner();
    ScriptRunner(const ScriptRunner &) = delete;
    ScriptRunner &operator=(const ScriptRunner &) = delete;

    /// new Function("input", "argument", body).call({}, input, argument) converted to a string.
    /// Objects are returned as JSON. Throws Error with the text of the JavaScript exception, e.g.
    /// "Error: Parse error on line 1…"; long running scripts are interrupted.
    QString run(const QString &body, const QString &input = {}, const QString &argument = {});
    /// Runs a generated parser: `code` + "return parser.parse(input);". Objects are returned as JSON.
    QString parse(const QString &code, const QString &input);
    /// Tokens the generated scanner finds, as listed by the scanner test of the compiler editor.
    QString scan(const QString &code, const QString &input);

    QStringList alerts() const; ///< texts the last script passed to alert()
    QByteArray sound() const;   ///< WAV file with everything the last script played, usually empty

    const QList<ScriptFile> &files() const; ///< passed to saveAs() or downloaded with a link
    const QString &copiedText() const;      ///< for the clipboard, null if nothing was copied

    void setTimeLimit(int milliseconds); ///< default 10000

private:
    struct Private;
    std::unique_ptr<Private> d;
};

} // namespace flaci::generator
