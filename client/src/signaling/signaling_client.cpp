#include "signaling_client.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonValue>

namespace lighicall {

SignalingClient::SignalingClient(QObject* parent)
    : QObject(parent)
{
    connect(&socket_, &QWebSocket::connected, this, &SignalingClient::on_connected);
    connect(&socket_, &QWebSocket::disconnected, this, &SignalingClient::on_disconnected);
    connect(&socket_, &QWebSocket::textMessageReceived, this, &SignalingClient::on_text_message);
    connect(&socket_,
            QOverload<QAbstractSocket::SocketError>::of(&QWebSocket::errorOccurred),
            this, &SignalingClient::on_error);
}

void SignalingClient::connect_to(const QString& url) {
    emit status_message(QString("Connecting to %1...").arg(url));
    socket_.open(QUrl(url));
}

void SignalingClient::disconnect_from_server() {
    join_after_connect_ = false;
    if (socket_.state() != QAbstractSocket::UnconnectedState) {
        socket_.close();
    }
}

bool SignalingClient::is_connected() const {
    return socket_.state() == QAbstractSocket::ConnectedState;
}

void SignalingClient::join(const QString& room, const QString& uid, const QString& name) {
    pending_room_ = room;
    pending_uid_  = uid;
    pending_name_ = name;

    if (!is_connected()) {
        join_after_connect_ = true;
        return;
    }

    QJsonObject obj{
        {"t", "join"},
        {"room", room},
        {"uid", uid},
        {"name", name},
    };
    send_json(obj);
}

void SignalingClient::leave() {
    if (!is_connected()) return;
    send_json(QJsonObject{{"t", "leave"}});
}

void SignalingClient::send_candidate(const QString& to_uid, const QString& addr) {
    if (!is_connected()) return;
    send_json(QJsonObject{
        {"t", "candidate"},
        {"to", to_uid},
        {"addr", addr},
    });
}

void SignalingClient::request_relay(const QString& to_uid) {
    if (!is_connected()) return;
    send_json(QJsonObject{
        {"t", "need_relay"},
        {"to", to_uid},
    });
}

void SignalingClient::send_json(const QJsonObject& obj) {
    const QByteArray data = QJsonDocument(obj).toJson(QJsonDocument::Compact);
    socket_.sendTextMessage(QString::fromUtf8(data));
}

void SignalingClient::on_connected() {
    emit connected();
    emit status_message("Signaling connected");
    if (join_after_connect_) {
        join_after_connect_ = false;
        join(pending_room_, pending_uid_, pending_name_);
    }
}

void SignalingClient::on_disconnected() {
    emit disconnected();
    emit status_message("Signaling disconnected");
}

void SignalingClient::on_error(QAbstractSocket::SocketError) {
    emit status_message(QString("Signaling error: %1").arg(socket_.errorString()));
}

void SignalingClient::on_text_message(const QString& message) {
    const QJsonDocument doc = QJsonDocument::fromJson(message.toUtf8());
    if (!doc.isObject()) return;
    const QJsonObject obj = doc.object();
    const QString type = obj.value("t").toString();

    if (type == "joined") {
        const QString room = obj.value("room").toString();
        QVector<PeerInfo> peers;
        const QJsonArray arr = obj.value("participants").toArray();
        for (const QJsonValue& v : arr) {
            const QJsonObject p = v.toObject();
            peers.push_back({p.value("uid").toString(), p.value("name").toString()});
        }
        emit joined(room, peers);
        emit status_message(QString("Joined room %1 (%2 peers)").arg(room).arg(peers.size()));
        return;
    }

    if (type == "peer_joined") {
        PeerInfo p{obj.value("uid").toString(), obj.value("name").toString()};
        emit peer_joined(p);
        emit status_message(QString("Peer joined: %1").arg(p.name));
        return;
    }

    if (type == "peer_left") {
        const QString uid = obj.value("uid").toString();
        emit peer_left(uid);
        emit status_message(QString("Peer left: %1").arg(uid));
        return;
    }

    if (type == "candidate") {
        emit candidate_received(obj.value("from").toString(), obj.value("addr").toString());
        return;
    }

    if (type == "err") {
        emit error_occurred(obj.value("code").toInt(), obj.value("msg").toString());
        emit status_message(QString("Server error: %1").arg(obj.value("msg").toString()));
        return;
    }

    if (type == "pong") {
        return;
    }
}

} // namespace lighicall
