// Stands in for the FLACI server: same functions and answers, data in memory.
#pragma once
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUrlQuery>

class FakeServer : public QTcpServer {
public:
    struct Request {
        QString function;
        QHash<QString, QString> parameters;
    };

    FakeServer()
    {
        folders.append(QJsonObject{{"ID", "1"}, {"Name", "Examples"}});
        connect(this, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *socket = nextPendingConnection()) {
                connect(socket, &QTcpSocket::readyRead, this, [this, socket] { receive(*socket); });
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            }
        });
        listen(QHostAddress::LocalHost);
    }
    QString address() const { return QStringLiteral("http://127.0.0.1:%1").arg(serverPort()); }

    QJsonObject insert(const QString &kind, QJsonObject item)
    {
        const QString id = QString::number(++lastId);
        item["ID"] = id;
        item["GUID"] = "g" + id;
        if (!item.contains("Public"))
            item["Public"] = "0";
        item["Changed"] = "2024-01-01 10:00:00";
        items[kind].insert(id, item);
        return item;
    }
    int count(const QString &function) const
    {
        return int(std::count_if(requests.cbegin(), requests.cend(),
                                 [&](const Request &request) { return request.function == function; }));
    }

    QHash<QString, QMap<QString, QJsonObject>> items; ///< by kind: Automaton, Grammar, TDiagram, Compiler
    QList<QJsonObject> users;
    QHash<QString, QString> passwords;
    QJsonArray folders;
    QList<Request> requests;
    QHash<QString, QByteArray> pages; ///< other files, by path
    bool isDown = false;

private:
    void receive(QTcpSocket &socket)
    {
        QByteArray &data = m_buffers[&socket];
        data += socket.readAll();
        const qsizetype end = data.indexOf("\r\n\r\n");
        if (end < 0)
            return;
        qsizetype length = 0;
        for (const QByteArray &line : data.first(end).split('\n'))
            if (line.toLower().startsWith("content-length:"))
                length = line.mid(15).trimmed().toLongLong();
        if (data.size() < end + 4 + length)
            return;
        const QByteArray path = data.split(' ').value(1);
        const QByteArray body = data.mid(end + 4, length);
        m_buffers.remove(&socket);
        if (isDown) {
            socket.abort();
            return;
        }
        QByteArray answer;
        QByteArray status = "200 OK";
        if (path.startsWith("/api/")) {
            Request request{QString::fromLatin1(path.mid(5)).remove(".php"), {}};
            for (const QByteArray &pair : body.split('&')) {
                const qsizetype equals = pair.indexOf('=');
                if (equals > 0)
                    request.parameters.insert(QString::fromUtf8(QByteArray::fromPercentEncoding(pair.first(equals))),
                                              QString::fromUtf8(QByteArray::fromPercentEncoding(pair.mid(equals + 1))));
            }
            requests.append(request);
            answer = QJsonDocument(handle(request)).toJson();
        } else if (pages.contains(QString::fromLatin1(path))) {
            answer = pages.value(QString::fromLatin1(path));
        } else {
            status = "404 Not Found";
        }
        socket.write("HTTP/1.1 " + status + "\r\nConnection: close\r\nContent-Length: "
                     + QByteArray::number(answer.size()) + "\r\n\r\n" + answer);
        socket.disconnectFromHost();
    }

    static QJsonObject failed(const char *error) { return {{"result", "FAILED"}, {"error", error}}; }
    QJsonObject accept(const QJsonObject &user)
    {
        m_session = user["ID"].toString();
        return {{"result", "OK"}, {"user", user}};
    }

    QJsonObject handle(const Request &request)
    {
        const auto &p = request.parameters;
        const QString &f = request.function;
        if (f == "registerUser") {
            const QString id = QString::number(100 + users.size());
            const QJsonObject user{{"ID", id}, {"Salt", "salt" + id}, {"Email", p["email"]}, {"Name", p["name"]},
                                   {"Surname", p["surname"]}, {"Publisher", "0"}, {"Admin", "0"}};
            users.append(user);
            passwords[id] = p["pass"];
            return accept(user);
        }
        if (f == "loginUser") {
            for (const QJsonObject &user : std::as_const(users)) {
                const QString id = user["ID"].toString();
                if (p.contains("uid") ? id == p["uid"] && user["Salt"] == p["salt"]
                                      : user["Email"] == p["email"] && passwords[id] == p["pass"])
                    return accept(user);
            }
            return failed("LOGINFAILED");
        }
        if (f == "logoutUser") {
            m_session.clear();
            return {{"result", "OK"}};
        }
        if (f == "forgotPassword") {
            for (const QJsonObject &user : std::as_const(users))
                if (user["Email"] == p["email"])
                    return {{"result", "OK"}};
            return failed("EMAILUNKNOWN");
        }
        if (f == "resetPassword") { // the real one sends a GUID, here it is the salt
            for (const QJsonObject &user : std::as_const(users))
                if (user["Email"] == p["email"] && user["Salt"] == p["salt"]) {
                    passwords[user["ID"].toString()] = p["pass"];
                    return accept(user);
                }
            return failed("LOGINFAILED");
        }
        if (f == "updateUser") {
            for (QJsonObject &user : users) {
                if (user["ID"] != p["uid"] || user["Salt"] != p["salt"])
                    continue;
                if (p.contains("newpass")) {
                    if (passwords[p["uid"]] != p["oldpass"])
                        return failed("LOGINFAILED");
                    passwords[p["uid"]] = p["newpass"];
                    user["Salt"] = user["Salt"].toString() + "x";
                }
                if (p.contains("name")) {
                    user["Name"] = p["name"];
                    user["Surname"] = p["surname"];
                }
                if (p.contains("email"))
                    user["Email"] = p["email"];
                return {{"result", "OK"}, {"Salt", user["Salt"]}};
            }
            return failed("LOGINFAILED");
        }
        if (f == "getPublicFolders")
            return {{"result", "OK"}, {"folders", folders}};

        struct Kind { const char *name; const char *item; const char *list; };
        static const Kind kinds[] = {{"Automaton", "automaton", "automatons"}, {"Grammar", "grammar", "grammars"},
                                     {"TDiagram", "diagram", "diagrams"}, {"Compiler", "compiler", "compilers"}};
        for (const Kind &kind : kinds) {
            QMap<QString, QJsonObject> &all = items[kind.name];
            if (f == QString("get%1s").arg(kind.name)) {
                QJsonArray result;
                for (const QJsonObject &item : std::as_const(all)) {
                    const bool matches = p.contains("GUID") ? item["GUID"] == p["GUID"]
                        : p.contains("public")              ? item["Public"] == "1"
                                                            : !m_session.isEmpty() && item["Owner"] == m_session;
                    if (matches)
                        result.append(item);
                }
                return {{"result", "OK"}, {kind.list, result}};
            }
            if (f == QString("get%1").arg(kind.name))
                return all.contains(p["id"]) ? QJsonObject{{"result", "OK"}, {kind.item, all[p["id"]]}}
                                             : failed("compiler not found");
            if (!f.endsWith(kind.name) || m_session.isEmpty())
                continue;
            if (f.startsWith("create")) {
                QJsonObject item{{"Owner", m_session}};
                store(item, p);
                return {{"result", "OK"}, {kind.item, insert(kind.name, item)}};
            }
            if (!all.contains(p["id"]) || all[p["id"]]["Owner"] != m_session)
                return failed("not found");
            QJsonObject &item = all[p["id"]];
            if (f.startsWith("save"))
                store(item, p);
            else if (f.startsWith("delete"))
                all.remove(p["id"]);
            else if (f.startsWith("unpublish"))
                item["Public"] = "0";
            else if (f.startsWith("publish"))
                item["Public"] = "1";
            return {{"result", "OK"}, {kind.item, all.value(p["id"])}};
        }
        return failed("unknown function");
    }
    static void store(QJsonObject &item, const QHash<QString, QString> &p)
    {
        static const QHash<QString, QString> names{
            {"name", "Name"}, {"description", "Description"}, {"JSON", "JSON"}, {"type", "Type"},
            {"language", "Language"}, {"GrammarText", "GrammarText"}, {"CreatedFrom", "CreatedFrom"},
            {"input", "InputLanguage"}, {"output", "OutputLanguage"}, {"generator", "Generator"},
            {"jscode", "JSCode"}, {"lastinput", "LastInput"}, {"LastInput", "LastInput"}};
        for (auto it = p.cbegin(); it != p.cend(); ++it)
            if (names.contains(it.key()))
                item[names[it.key()]] = it.value();
    }

    int lastId = 1000;
    QString m_session;
    QHash<QTcpSocket *, QByteArray> m_buffers;
};
