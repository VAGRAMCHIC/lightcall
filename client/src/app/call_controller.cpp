#include "call_controller.h"

#include <QTimer>
#include <QHostAddress>
#include <QNetworkInterface>
#include <sstream>

namespace lighicall {

namespace {
QString guess_local_ip() {
    const auto interfaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface& iface : interfaces) {
        if (!(iface.flags() & QNetworkInterface::IsUp) ||
            !(iface.flags() & QNetworkInterface::IsRunning) ||
            (iface.flags() & QNetworkInterface::IsLoopBack)) {
            continue;
        }
        for (const QNetworkAddressEntry& entry : iface.addressEntries()) {
            const QHostAddress ip = entry.ip();
            if (ip.protocol() == QAbstractSocket::IPv4Protocol) {
                return ip.toString();
            }
        }
    }
    return QStringLiteral("127.0.0.1");
}
} // namespace

CallController::CallController(QObject* parent)
    : QObject(parent)
    , bitrate_(32000)
{
    audio_     = std::make_unique<AudioEngine>();
    net_       = std::make_unique<NetworkEngine>();
    signaling_ = std::make_unique<SignalingClient>();

    connect(signaling_.get(), &SignalingClient::status_message,
            this, &CallController::status_changed);
    connect(signaling_.get(), &SignalingClient::joined,
            this, &CallController::on_signaling_joined);
    connect(signaling_.get(), &SignalingClient::peer_joined,
            this, &CallController::on_peer_joined);
    connect(signaling_.get(), &SignalingClient::peer_left,
            this, &CallController::on_peer_left);
    connect(signaling_.get(), &SignalingClient::candidate_received,
            this, &CallController::on_candidate);
}

CallController::~CallController() {
    stop_media();
}

bool CallController::start_media(uint16_t local_port) {
    if (is_running()) return true;

    local_port_ = net_->start(local_port);
    if (local_port_ == 0) {
        emit status_changed("Failed to bind UDP socket");
        return false;
    }

    public_ip_hint_ = guess_local_ip();

    audio_->set_encoded_callback([this](const uint8_t* data, size_t len,
                                        uint16_t seq, uint8_t ts,
                                        bool dtx, bool marker) {
        on_encoded(data, len, seq, ts, dtx, marker);
    });

    net_->set_voice_callback([this](const uint8_t* payload, size_t len,
                                    uint16_t seq, bool fec, bool dtx, bool marker) {
        on_voice_received(payload, len, seq, fec, dtx, marker);
    });

    net_->set_receiver_report_callback([this](const std::string& peer,
                                              uint16_t lost, uint16_t expected, uint16_t rtt) {
        on_receiver_report(peer, lost, expected, rtt);
    });

    if (!audio_->init(bitrate_.bitrate())) {
        net_->stop();
        emit status_changed("Failed to init audio (Opus/miniaudio)");
        return false;
    }
    if (!audio_->start()) {
        net_->stop();
        emit status_changed("Failed to start audio devices");
        return false;
    }

    emit status_changed(QString("Running on %1:%2 (br=%3)")
                            .arg(public_ip_hint_)
                            .arg(local_port_)
                            .arg(bitrate_.bitrate()));

    // Best-effort STUN (same UDP socket as voice)
    refresh_public_address();

    auto* timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this]() {
        auto ids = net_->peer_ids();
        std::ostringstream oss;
        oss << "br=" << bitrate_.bitrate()
            << " loss_ewma=" << static_cast<int>(bitrate_.loss_ewma() * 100) << "%"
            << " | ";
        if (ids.empty()) {
            oss << "No peers";
        } else {
            for (const auto& id : ids) {
                auto st = net_->peer_stats(id);
                oss << id << ": s=" << st.packets_sent
                    << " r=" << st.packets_received
                    << " L=" << st.packets_lost
                    << " rtt=" << st.rtt_ms
                    << " remL=" << st.remote_lost << " | ";
            }
        }
        emit stats_updated(QString::fromStdString(oss.str()));
    });
    timer->start(1000);

    return true;
}

void CallController::stop_media() {
    if (signaling_) {
        signaling_->leave();
        signaling_->disconnect_from_server();
    }
    if (audio_) audio_->stop();
    if (net_)   net_->stop();
    local_port_ = 0;
    emit status_changed("Stopped");
}

void CallController::add_peer(const QString& user_id, const QString& ip, uint16_t port) {
    if (!net_) return;
    net_->add_peer(user_id.toStdString(), {ip.toStdString(), port});
    emit status_changed(QString("Peer added: %1 (%2:%3)").arg(user_id, ip).arg(port));
}

void CallController::remove_peer(const QString& user_id) {
    if (!net_) return;
    net_->remove_peer(user_id.toStdString());
    emit status_changed(QString("Peer removed: %1").arg(user_id));
}

void CallController::clear_peers() {
    if (net_) net_->clear_peers();
}

void CallController::connect_signaling(const QString& url) {
    if (signaling_) signaling_->connect_to(url);
}

void CallController::join_room(const QString& room, const QString& uid, const QString& name) {
    self_uid_ = uid;
    if (signaling_) signaling_->join(room, uid, name);
}

void CallController::leave_room() {
    if (signaling_) signaling_->leave();
}

bool CallController::is_running() const {
    return audio_ && audio_->is_running() && net_ && net_->is_running();
}

uint16_t CallController::local_port() const {
    return local_port_;
}

void CallController::set_muted(bool muted) {
    muted_ = muted;
    emit status_changed(muted_ ? "Muted" : "Unmuted");
}

void CallController::on_encoded(const uint8_t* data, size_t len,
                                uint16_t sequence, uint8_t timestamp,
                                bool dtx, bool marker) {
    if (muted_) return;
    if (net_) {
        net_->send_voice(data, len, sequence, timestamp, dtx, marker);
    }
}

void CallController::on_voice_received(const uint8_t* payload, size_t len,
                                       uint16_t sequence, bool fec,
                                       bool /*dtx*/, bool /*marker*/) {
    if (audio_) {
        audio_->push_remote_packet(payload, len, sequence, fec);
    }
}

void CallController::on_receiver_report(const std::string& peer_id,
                                        uint16_t lost_delta,
                                        uint16_t expected_delta,
                                        uint16_t rtt_ms) {
    if (bitrate_.on_report(lost_delta, expected_delta, rtt_ms)) {
        if (audio_) {
            audio_->set_bitrate(bitrate_.bitrate());
        }
        emit status_changed(
            QString("Bitrate adapted → %1 bps (peer %2, lost=%3/%4 rtt=%5)")
                .arg(bitrate_.bitrate())
                .arg(QString::fromStdString(peer_id))
                .arg(lost_delta)
                .arg(expected_delta)
                .arg(rtt_ms));
    }
}

void CallController::publish_local_candidate_to(const QString& peer_uid) {
    if (!signaling_ || local_port_ == 0) return;
    const QString addr = QString("%1:%2").arg(public_ip_hint_).arg(local_port_);
    signaling_->send_candidate(peer_uid, addr);
}

void CallController::on_signaling_joined(const QString& /*room*/,
                                         const QVector<PeerInfo>& participants) {
    for (const PeerInfo& p : participants) {
        if (p.uid == self_uid_) continue;
        publish_local_candidate_to(p.uid);
    }
}

void CallController::on_peer_joined(const PeerInfo& peer) {
    if (peer.uid == self_uid_) return;
    publish_local_candidate_to(peer.uid);
}

void CallController::on_peer_left(const QString& uid) {
    remove_peer(uid);
}

void CallController::on_candidate(const QString& from_uid, const QString& addr) {
    const int colon = addr.lastIndexOf(':');
    if (colon <= 0) return;
    const QString ip = addr.left(colon);
    bool ok = false;
    const uint16_t port = addr.mid(colon + 1).toUShort(&ok);
    if (!ok || port == 0) return;
    add_peer(from_uid, ip, port);
}


void CallController::refresh_public_address(const QString& stun_host, quint16 stun_port) {
    if (!net_ || !net_->is_running()) {
        emit status_changed("STUN: media not running");
        return;
    }
    emit status_changed(QString("STUN query %1:%2 ...").arg(stun_host).arg(stun_port));
    auto ep = net_->discover_public_address(stun_host.toStdString(), stun_port);
    if (!ep) {
        emit status_changed("STUN failed — using local IP for candidates");
        return;
    }
    public_ip_hint_ = QString::fromStdString(ep->ip);
    // mapped port is the one to advertise
    local_port_ = ep->port;
    emit status_changed(QString("STUN OK: %1:%2").arg(public_ip_hint_).arg(local_port_));
}

} // namespace lighicall
