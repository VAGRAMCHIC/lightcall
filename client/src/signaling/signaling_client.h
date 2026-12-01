#pragma once

#include <QObject>
#include <QWebSocket>
#include <QString>
#include <QVector>

namespace lighicall {

struct PeerInfo {
    QString uid;
    QString name;
};

class SignalingClient : public QObject {
    Q_OBJECT
public:
    explicit SignalingClient(QObject* parent = nullptr);

    void connect_to(const QString& url); // e.g. ws://127.0.0.1:8080/ws
    void disconnect_from_server();

    void join(const QString& room, const QString& uid, const QString& name);
    void leave();
    void send_candidate(const QString& to_uid, const QString& addr);
    void request_relay(const QString& to_uid);

    bool is_connected() const;

signals:
    void connected();
    void disconnected();
    void joined(const QString& room, const QVector<PeerInfo>& participants);
    void peer_joined(const PeerInfo& peer);
    void peer_left(const QString& uid);
    void candidate_received(const QString& from_uid, const QString& addr);
    void error_occurred(int code, const QString& message);
    void status_message(const QString& text);

private slots:
    void on_connected();
    void on_disconnected();
    void on_text_message(const QString& message);
    void on_error(QAbstractSocket::SocketError error);

private:
    void send_json(const QJsonObject& obj);

    QWebSocket socket_;
    QString pending_room_;
    QString pending_uid_;
    QString pending_name_;
    bool join_after_connect_ = false;
};

} // namespace lighicall
