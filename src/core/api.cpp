#include "api.h"
#include "i18n.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QUrl>

namespace flaci {

namespace {
constexpr int Timeout = 15000;
}

Api &Api::instance()
{
    static QPointer<Api> api;
    if (!api)
        api = new Api(QCoreApplication::instance());
    return *api;
}

Api::Api(QObject *parent) : QObject(parent), m_network(new QNetworkAccessManager(this)) {}

QNetworkReply *Api::post(const QString &function, const Parameters &parameters)
{
    QByteArray body;
    for (auto it = parameters.cbegin(); it != parameters.cend(); ++it) {
        if (!body.isEmpty())
            body += '&';
        body += QUrl::toPercentEncoding(it.key()) + '=' + QUrl::toPercentEncoding(it.value());
    }
    QNetworkRequest request(QUrl(QStringLiteral("%1/api/%2.php").arg(m_server, function)));
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/x-www-form-urlencoded"));
    request.setTransferTimeout(Timeout);
    return m_network->post(request, body);
}

std::optional<QJsonObject> Api::read(QNetworkReply &reply)
{
    if (reply.error() != QNetworkReply::NoError)
        return {};
    const QJsonDocument document = QJsonDocument::fromJson(reply.readAll());
    if (!document.isObject())
        return {};
    return document.object();
}

void Api::send(const QString &function, const Parameters &parameters,
               const std::function<void(std::optional<QJsonObject>)> &done)
{
    if (!isEnabled()) {
        QMetaObject::invokeMethod(this, [done] { done({}); }, Qt::QueuedConnection);
        return;
    }
    QNetworkReply *reply = post(function, parameters);
    connect(reply, &QNetworkReply::finished, this, [reply, done] {
        reply->deleteLater();
        done(read(*reply));
    });
}

QJsonObject Api::call(const QString &function, const Parameters &parameters)
{
    std::optional<QJsonObject> answer;
    if (isEnabled()) {
        const std::unique_ptr<QNetworkReply> reply(post(function, parameters));
        QEventLoop loop;
        connect(reply.get(), &QNetworkReply::finished, &loop, &QEventLoop::quit);
        ++m_waiting;
        if (!reply->isFinished())
            loop.exec(QEventLoop::ExcludeUserInputEvents);
        --m_waiting;
        answer = read(*reply);
    }
    if (!answer)
        throw Error(T("ERRORS.SERVERERROR"));
    if (!isOk(*answer))
        throw ServerRefusal(errorText(*answer));
    return *answer;
}

bool Api::isOk(const QJsonObject &answer) { return answer.value(QLatin1String("result")) == QLatin1String("OK"); }

QString Api::errorText(const QJsonObject &answer)
{
    const QString error = answer.value(QLatin1String("error")).toString();
    if (error.isEmpty())
        return T("ERRORS.SERVERERROR");
    const QString key = QStringLiteral("ERRORS.") + error;
    const QString text = T(key);
    return text == key ? error : text;
}

} // namespace flaci
