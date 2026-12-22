#include "js.h"

#include <QLocale>
#include <QRandomGenerator>
#include <cmath>

namespace flaci::js {

static QRandomGenerator &generator()
{
    static QRandomGenerator instance = QRandomGenerator::securelySeeded();
    return instance;
}

double random() { return generator().generateDouble(); }

int randomInt(int bound) { return bound <= 0 ? 0 : int(random() * bound); }

void seed(quint32 value) { generator().seed(value); }

QString number(double value)
{
    if (value == 0)
        return QStringLiteral("0");
    if (std::isnan(value))
        return QStringLiteral("NaN");
    if (std::isinf(value))
        return value > 0 ? QStringLiteral("Infinity") : QStringLiteral("-Infinity");
    return QString::number(value, 'f', QLocale::FloatingPointShortest);
}

double round(double value) { return std::floor(value + 0.5); }

double fixed2(double value) { return QString::number(value, 'f', 2).toDouble(); }

void sort(QStringList &list) { std::stable_sort(list.begin(), list.end()); }

QStringList objectKeyOrder(const QStringList &insertionOrder)
{
    QList<quint32> indices;
    QStringList names;
    for (const QString &key : insertionOrder) {
        bool ok = false;
        const quint32 index = key.toUInt(&ok);
        if (ok && index != 0xffffffffu && QString::number(index) == key) {
            if (!indices.contains(index))
                indices.append(index);
        } else if (!names.contains(key)) {
            names.append(key);
        }
    }
    std::sort(indices.begin(), indices.end());
    QStringList result;
    for (quint32 index : std::as_const(indices))
        result.append(QString::number(index));
    return result + names;
}

QString replaceFirst(QString text, const QString &pattern, const QString &replacement)
{
    const qsizetype position = text.indexOf(pattern);
    if (position >= 0)
        text.replace(position, pattern.size(), replacement);
    return text;
}

QString escapeRegExp(const QString &text)
{
    static const QString special = QStringLiteral("-[]/{}()*+?.\\^$|");
    QString result;
    result.reserve(text.size() * 2);
    for (QChar c : text) {
        if (special.contains(c))
            result += QLatin1Char('\\');
        result += c;
    }
    return result;
}

} // namespace flaci::js
