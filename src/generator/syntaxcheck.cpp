#include "jison.h"

#include <QJSEngine>
#include <QRegularExpression>

namespace flaci::generator {

struct SyntaxCheck::Private {
    QJSEngine engine;
    QJSValue function;
    QJSValue expression;
};

SyntaxCheck::SyntaxCheck() : d(std::make_unique<Private>())
{
    d->function = d->engine.evaluate(QStringLiteral(
        "(function (body) { try { new Function(body); return ''; } catch (e) { return String(e); } })"));
    d->expression = d->engine.evaluate(QStringLiteral(
        "(function (source) { try { return new RegExp(source).test('') ? 2 : 1; } catch (e) { return 0; } })"));
}

SyntaxCheck::~SyntaxCheck() = default;

void SyntaxCheck::functionBody(const QString &body)
{
    const QString error = d->function.call({body}).toString();
    if (!error.isEmpty())
        throw Error(error);
}

void SyntaxCheck::regExp(const QString &source)
{
    if (d->expression.call({source}).toInt() != 0)
        return;
    QString message = QStringLiteral("SyntaxError: Invalid regular expression: /%1/").arg(source);
    const QRegularExpression expression(source);
    if (!expression.isValid())
        message += QStringLiteral(": ") + expression.errorString();
    throw Error(message);
}

bool SyntaxCheck::matchesEmpty(const QString &source) { return d->expression.call({source}).toInt() == 2; }

} // namespace flaci::generator
