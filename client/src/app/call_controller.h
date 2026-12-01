#pragma once

#include "audio/audio_engine.h"
#include "audio/bitrate_controller.h"
#include "net/network_engine.h"
#include "signaling/signaling_client.h"

#include <QObject>
#include <QString>
#include <memory>

namespace lighicall {

class CallController : public QObject {
    Q_OBJECT
public:
    explicit CallController(QObject* parent = nullptr);
    ~CallController() override;

    bool start_media(uint16_t local_port = 0);
    void stop_media();

    void add_peer(const QString& user_id, const QString& ip, uint16_t port);
    void remove_peer(const QString& user_id);
    void clear_peers();

    void connect_signaling(const QString& url);
    void join_room(const QString& room, const QString& uid, const QString& name);
    void leave_room();

    // STUN: refresh mapped public address used in candidates
    void refresh_public_address(const QString& stun_host = QStringLiteral("stun.l.google.com"),
                                quint16 stun_port = 19302);

    bool is_running() const;
    uint16_t local_port() const;

    void set_muted(bool muted);
    bool is_muted() const { return muted_; }

    int current_bitrate() const { return bitrate_.bitrate(); }

signals:
    void status_changed(const QString& text);
    void stats_updated(const QString& text);

private:
    void on_encoded(const uint8_t* data, size_t len,
                    uint16_t sequence, uint8_t timestamp,
                    bool dtx, bool marker);

    void on_voice_received(const uint8_t* payload, size_t len,
                           uint16_t sequence, bool fec, bool dtx, bool marker);

    void on_receiver_report(const std::string& peer_id,
                            uint16_t lost_delta, uint16_t expected_delta, uint16_t rtt_ms);

    void publish_local_candidate_to(const QString& peer_uid);
    void on_signaling_joined(const QString& room, const QVector<PeerInfo>& participants);
    void on_peer_joined(const PeerInfo& peer);
    void on_peer_left(const QString& uid);
    void on_candidate(const QString& from_uid, const QString& addr);

    std::unique_ptr<AudioEngine>      audio_;
    std::unique_ptr<NetworkEngine>    net_;
    std::unique_ptr<SignalingClient>  signaling_;
    BitrateController                 bitrate_;

    bool muted_ = false;
    uint16_t local_port_ = 0;
    QString self_uid_;
    QString public_ip_hint_;
};

} // namespace lighicall
