#include "account.h"
#include "api.h"
#include "i18n.h"
#include "js.h"
#include "storage.h"

#include <QRegularExpression>

namespace flaci {

namespace {

const QString IdKey = QStringLiteral("userid");
const QString SaltKey = QStringLiteral("salt");
const QString EmailKey = QStringLiteral("email");
constexpr int MinimumPassword = 5;

void checkEmail(const QString &email)
{
    static const QRegularExpression valid(QStringLiteral(R"(^[a-zA-Z0-9_.+-]+@[a-zA-Z0-9-]+\.[a-zA-Z0-9-.]+$)"));
    if (!valid.match(email).hasMatch())
        throw Error(T("ERRORS.INVALIDEMAIL"));
}

void checkPassword(const QString &password)
{
    if (password.size() < MinimumPassword)
        throw Error(T("ERRORS.PASSWORDTOOSHORT"));
}

} // namespace

Account &Account::instance()
{
    static Account account;
    return account;
}

bool Account::exists()
{
    const Storage &storage = Storage::instance();
    return !storage.value(IdKey).isEmpty() && !storage.value(SaltKey).isEmpty();
}

QString Account::lastEmail() { return Storage::instance().value(EmailKey); }

void Account::accept(const QJsonObject &user)
{
    const auto text = [&user](const char *key) { return user.value(QLatin1String(key)).toVariant().toString(); };
    if (text("ID").isEmpty())
        throw Error(T("ERRORS.SERVERERROR"));
    m_user = {text("ID"),    text("Salt"),  text("Name"),
              text("Surname"), text("Email"), text("Publisher") == QLatin1String("1")};
    const QString previous = Storage::instance().value(IdKey);
    Storage::instance().setValue(SaltKey, m_user.salt);
    Storage::instance().setValue(IdKey, m_user.id);
    emit loggedIn(!previous.isEmpty() && previous != m_user.id);
    emit changed();
}

void Account::resume()
{
    if (!exists() || isLoggedIn())
        return;
    const Storage &storage = Storage::instance();
    Api::instance().send(
        QStringLiteral("loginUser"),
        {{QStringLiteral("uid"), storage.value(IdKey)}, {QStringLiteral("salt"), storage.value(SaltKey)}},
        [this](const std::optional<QJsonObject> &answer) {
            if (answer && Api::isOk(*answer) && !isLoggedIn())
                accept(answer->value(QLatin1String("user")).toObject());
        });
}

void Account::login(const QString &email, const QString &password)
{
    Storage::instance().setValue(EmailKey, email);
    const QJsonObject answer = Api::instance().call(
        QStringLiteral("loginUser"), {{QStringLiteral("email"), email}, {QStringLiteral("pass"), password}});
    accept(answer.value(QLatin1String("user")).toObject());
}

void Account::registerUser(const QString &email, const QString &password, const QString &name,
                           const QString &surname)
{
    checkPassword(password);
    checkEmail(email);
    Storage::instance().setValue(EmailKey, email);
    const QJsonObject answer = Api::instance().call(QStringLiteral("registerUser"),
                                                    {{QStringLiteral("email"), email},
                                                     {QStringLiteral("pass"), password},
                                                     {QStringLiteral("name"), name},
                                                     {QStringLiteral("surname"), surname}});
    accept(answer.value(QLatin1String("user")).toObject());
}

void Account::requestPassword(const QString &email)
{
    checkEmail(email);
    Storage::instance().setValue(EmailKey, email);
    Api::instance().call(QStringLiteral("forgotPassword"), {{QStringLiteral("email"), email}});
}

void Account::resetPassword(const QString &email, const QString &salt, const QString &password)
{
    checkPassword(password);
    Storage::instance().setValue(EmailKey, email);
    accept(Api::instance()
               .call(QStringLiteral("resetPassword"),
                     {{QStringLiteral("salt"), salt}, {QStringLiteral("email"), email}, {QStringLiteral("pass"), password}})
               .value(QLatin1String("user"))
               .toObject());
}

QJsonObject Account::update(QHash<QString, QString> parameters) const
{
    parameters.insert(QStringLiteral("uid"), m_user.id);
    parameters.insert(QStringLiteral("salt"), m_user.salt);
    return Api::instance().call(QStringLiteral("updateUser"), parameters);
}

void Account::changePassword(const QString &current, const QString &next)
{
    checkPassword(next);
    const QJsonObject answer = update({{QStringLiteral("newpass"), next}, {QStringLiteral("oldpass"), current}});
    m_user.salt = answer.value(QLatin1String("Salt")).toVariant().toString();
    Storage::instance().setValue(SaltKey, m_user.salt);
}

void Account::changeName(const QString &name, const QString &surname)
{
    update({{QStringLiteral("name"), name}, {QStringLiteral("surname"), surname}});
    m_user.name = name;
    m_user.surname = surname;
    emit changed();
}

void Account::changeEmail(const QString &email)
{
    checkEmail(email);
    update({{QStringLiteral("email"), email}});
    m_user.email = email;
    emit changed();
}

void Account::logout()
{
    Api::instance().send(QStringLiteral("logoutUser"), {}, [](const std::optional<QJsonObject> &) {});
    m_user = {};
    Storage::instance().setValue(SaltKey, QString());
    Storage::instance().setValue(IdKey, QString());
    emit changed();
}

} // namespace flaci
