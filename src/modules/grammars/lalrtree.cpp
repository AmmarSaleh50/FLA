#include "lalrtree.h"
#include "generator/generator.h"

#include <QJsonArray>
#include <QJsonDocument>

namespace flaci::grammars {

TreeNode lalrTree(const Grammar &grammar, const QString &word)
{
    const QJsonObject definition{
        {QStringLiteral("bnf"), grammar.rulesToJson()},
        {QStringLiteral("lex"), QJsonObject{{QStringLiteral("rules"), grammar.lexToJson()}}},
    };
    const QString code = generator::generateLALR(definition).code;
    generator::ScriptRunner runner;
    const QString tree = runner.parse(code, QString(word).replace(QLatin1Char(' '), QChar(0x00A0)));
    const QJsonDocument document = QJsonDocument::fromJson(tree.toUtf8());
    if (!document.isObject())
        throw Error(tree);
    return displayTree(document.object(), grammar);
}

} // namespace flaci::grammars
