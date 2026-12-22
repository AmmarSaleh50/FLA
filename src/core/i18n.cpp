#include "i18n.h"
#include "resources.h"
#include "storage.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QRegularExpression>
#include <functional>

namespace flaci {

namespace {

void flatten(const QJsonObject &object, const QString &prefix, QHash<QString, QString> &out)
{
    for (auto it = object.begin(); it != object.end(); ++it) {
        if (it->isObject())
            flatten(it->toObject(), prefix + it.key() + QLatin1Char('.'), out);
        else
            out.insert(prefix + it.key(), it->toString());
    }
}

const QString LanguageKey = QStringLiteral("language");
const QString TranslationsKey = QStringLiteral("translations");

QJsonObject nested(const QHash<QString, QString> &texts)
{
    std::function<void(QJsonObject &, const QStringList &, const QString &)> insert =
        [&insert](QJsonObject &object, const QStringList &path, const QString &text) {
            if (path.size() == 1) {
                object.insert(path.first(), text);
                return;
            }
            QJsonObject child = object.value(path.first()).toObject();
            insert(child, path.mid(1), text);
            object.insert(path.first(), child);
        };
    QJsonObject result;
    for (auto it = texts.cbegin(); it != texts.cend(); ++it)
        insert(result, it.key().split(QLatin1Char('.')), it.value());
    return result;
}

} // namespace

I18n &I18n::instance()
{
    static I18n i18n;
    return i18n;
}

I18n::I18n()
{
    for (const QString &language : {QStringLiteral("DE"), QStringLiteral("EN")}) {
        const QByteArray data = readResource(QStringLiteral("i18n/%1.json").arg(language));
        flatten(QJsonDocument::fromJson(data).object(), QString(), m_texts[language]);
    }
    const QJsonObject own = QJsonDocument::fromJson(Storage::instance().value(TranslationsKey).toUtf8()).object();
    for (const QString &language : allLanguages())
        flatten(own.value(language).toObject(), QString(), m_own[language]);
    const QString system = QLocale::system().name().left(2).toUpper();
    m_language = Storage::instance().value(LanguageKey, m_texts.contains(system) ? system : QStringLiteral("DE"));
    if (!allLanguages().contains(m_language))
        m_language = QStringLiteral("DE");
}

void I18n::setLanguage(const QString &language)
{
    if (language == m_language || !allLanguages().contains(language))
        return;
    m_language = language;
    Storage::instance().setValue(LanguageKey, language);
    emit languageChanged();
}

QStringList I18n::allLanguages()
{
    static const QStringList all{QStringLiteral("DE"), QStringLiteral("EN"), QStringLiteral("FR"), QStringLiteral("IT"),
                                 QStringLiteral("NL"), QStringLiteral("RU"), QStringLiteral("PL"), QStringLiteral("CZ")};
    return all;
}

QStringList I18n::languages() const
{
    QStringList result{QStringLiteral("EN"), QStringLiteral("DE")};
    for (const QString &language : allLanguages())
        if (!result.contains(language) && !m_own.value(language).isEmpty())
            result.append(language);
    return result;
}

QStringList I18n::keys() const
{
    QStringList result = m_texts.value(QStringLiteral("DE")).keys();
    result.sort();
    return result;
}

QString I18n::text(const QString &language, const QString &key) const
{
    return m_own.value(language).value(key, m_texts.value(language).value(key));
}

void I18n::setText(const QString &language, const QString &key, const QString &text)
{
    if (text.isEmpty() || text == m_texts.value(language).value(key))
        m_own[language].remove(key);
    else
        m_own[language].insert(key, text);
    QJsonObject all;
    for (auto it = m_own.cbegin(); it != m_own.cend(); ++it)
        if (!it->isEmpty())
            all.insert(it.key(), nested(*it));
    Storage::instance().setValue(TranslationsKey, QString::fromUtf8(QJsonDocument(all).toJson(QJsonDocument::Compact)));
}

QByteArray I18n::toJson(const QString &language) const
{
    QHash<QString, QString> texts = m_texts.value(language);
    texts.insert(m_own.value(language));
    return QJsonDocument(nested(texts)).toJson();
}

QString I18n::translate(const QString &key, const QHash<QString, QString> &parameters) const
{
    const QHash<QString, QString> german = m_texts.value(QStringLiteral("DE"));
    QString text = this->text(m_language, key);
    if (text.isEmpty())
        text = german.value(key, key);
    static const QRegularExpression placeholder(QStringLiteral(R"(\{\{\s*(\w+)\s*\}\})"));
    qsizetype position = 0;
    for (auto match = placeholder.match(text); match.hasMatch(); match = placeholder.match(text, position)) {
        const QString value = parameters.value(match.captured(1));
        text.replace(match.capturedStart(), match.capturedLength(), value);
        position = match.capturedStart() + value.size();
    }
    return text;
}

} // namespace flaci
