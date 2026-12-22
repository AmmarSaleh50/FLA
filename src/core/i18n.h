// Translations from the original i18n/*.json files; German is the fallback.
#pragma once
#include <QHash>
#include <QObject>
#include <QStringList>

namespace flaci {

class I18n : public QObject {
    Q_OBJECT
public:
    static I18n &instance();

    QString language() const { return m_language; }
    void setLanguage(const QString &language); ///< one of allLanguages(); persisted
    static QStringList allLanguages();
    QStringList languages() const; ///< complete ones and those the user has translated

    // translations by the user, stored with the documents
    QStringList keys() const; ///< sorted
    QString text(const QString &language, const QString &key) const; ///< empty if there is no translation
    void setText(const QString &language, const QString &key, const QString &text); ///< empty restores the original
    QByteArray toJson(const QString &language) const; ///< in the format of the i18n files
    void refresh() { emit languageChanged(); }
    /// `key` like "AUTOEDIT.TYPE"; {{NAME}} placeholders are replaced by the parameters.
    QString translate(const QString &key, const QHash<QString, QString> &parameters = {}) const;

signals:
    void languageChanged();

private:
    I18n();
    QHash<QString, QHash<QString, QString>> m_texts;
    QHash<QString, QHash<QString, QString>> m_own; ///< changes of the user
    QString m_language;
};

inline QString T(const char *key, const QHash<QString, QString> &parameters = {})
{
    return I18n::instance().translate(QString::fromLatin1(key), parameters);
}
inline QString T(const QString &key, const QHash<QString, QString> &parameters = {})
{
    return I18n::instance().translate(key, parameters);
}

} // namespace flaci
