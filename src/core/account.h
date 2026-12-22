// The account at the FLACI server. Without one the program works offline.
#pragma once
#include <QJsonObject>
#include <QObject>
#include <QString>

namespace flaci {

class Account : public QObject {
    Q_OBJECT
public:
    struct User {
        QString id;
        QString salt; ///< replaces the password when logging in again
        QString name;
        QString surname;
        QString email;
        bool publisher = false;
    };

    static Account &instance();

    bool isLoggedIn() const { return !m_user.id.isEmpty(); }
    /// Stays true without a connection: changes are kept until the server can be reached.
    static bool exists();
    const User &user() const { return m_user; }
    static QString lastEmail();

    void resume(); ///< logs in again with the stored data, without waiting
    // These wait for the server and throw Error.
    void login(const QString &email, const QString &password);
    void registerUser(const QString &email, const QString &password, const QString &name, const QString &surname);
    void requestPassword(const QString &email); ///< sends an email with a link to the web page
    /// Uses the data from the link in that email and logs in.
    void resetPassword(const QString &email, const QString &salt, const QString &password);
    void changePassword(const QString &current, const QString &next);
    void changeName(const QString &name, const QString &surname);
    void changeEmail(const QString &email);
    void logout(); ///< the caller has to use Sync::detach() before

signals:
    /// The stored items have to be synchronised. `otherUser`: they belong to another account, see Sync::detach().
    void loggedIn(bool otherUser);
    void changed();

private:
    Account() = default;
    void accept(const QJsonObject &user);
    QJsonObject update(QHash<QString, QString> parameters) const;
    User m_user;
};

} // namespace flaci
