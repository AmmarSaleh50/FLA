// Connection to the FLACI server (https://flaci.com/api/<function>.php).
#pragma once
#include "js.h"

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <functional>
#include <optional>

class QNetworkAccessManager;
class QNetworkReply;

namespace flaci {

/// The server has answered, but not carried out the request.
class ServerRefusal : public Error {
public:
    using Error::Error;
};

class Api : public QObject {
    Q_OBJECT
public:
    using Parameters = QHash<QString, QString>;

    static Api &instance();

    /// Address without trailing slash. Without a server nothing is ever sent, this is the default.
    void setServer(const QString &url) { m_server = url; }
    bool isEnabled() const { return !m_server.isEmpty(); }

    /// `done` receives the answer or nothing if the server cannot be reached.
    void send(const QString &function, const Parameters &parameters,
              const std::function<void(std::optional<QJsonObject>)> &done);
    /// Waits for the answer without accepting user input. Throws Error if there is none and
    /// ServerRefusal if it reports a failure.
    QJsonObject call(const QString &function, const Parameters &parameters);

    bool isWaiting() const { return m_waiting > 0; } ///< call() is in progress

    static bool isOk(const QJsonObject &answer);
    static QString errorText(const QJsonObject &answer);

private:
    explicit Api(QObject *parent);
    QNetworkReply *post(const QString &function, const Parameters &parameters);
    static std::optional<QJsonObject> read(QNetworkReply &reply);

    QString m_server;
    int m_waiting = 0;
    QNetworkAccessManager *m_network;
};

} // namespace flaci
