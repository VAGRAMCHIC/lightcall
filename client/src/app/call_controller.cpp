#include "call_controller.h"

#include <QTimer>
#include <sstream>

namespace lighicall {

CallController::CallController(QObject* parent)
    : QObject(parent)
{
    audio_ = std::make_unique<AudioEngine>();
    net_   = std::make_unique<NetworkEngine>();
}

CallController::~CallController() {
    stop_media();
}

bool CallController::start_media(uint16_t local_port) {
    if (is_running()) return true;

    // Network first
    local_port_ = net_->start(local_port);
    if (local_port_ == 0) {
        emit status_changed("Failed to bind UDP socket");
        return false;
    }

    // Wire audio → network
    audio_->set_encoded_callback([this](const uint8_t* data, size_t len,
                                        uint16_t seq, uint8_t ts,
                                        bool dtx, bool marker) {
        on_encoded(data, len, seq, ts, dtx, marker);
    });

    // Wire network → audio
    net_->set_voice_callback([this](const uint8_t* payload, size_t len,
                                    uint16_t seq, bool fec, bool dtx, bool marker) {
        on_voice_received(payload, len, seq, fec, dtx, marker);
    });

    if (!audio_->init(32000)) {
        net_->stop();
        emit status_changed("Failed to init audio (Opus/miniaudio)");
        return false;
    }

    if (!audio_->start()) {
        net_->stop();
        emit status_changed("Failed to start audio devices");
        return false;
    }

    emit status_changed(QString("Running on UDP port %1").arg(local_port_));

    // Simple stats timer
    auto* timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this]() {
        auto ids = net_->peer_ids();
        if (ids.empty()) {
            emit stats_updated("No peers");
            return;
        }
        std::ostringstream oss;
        for (const auto& id : ids) {
            auto st = net_->peer_stats(id);
            oss << id << ": sent=" << st.packets_sent
                << " recv=" << st.packets_received
                << " lost=" << st.packets_lost
                << " rtt=" << st.rtt_ms << "ms | ";
        }
        emit stats_updated(QString::fromStdString(oss.str()));
    });
    timer->start(1000);

    return true;
}

void CallController::stop_media() {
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

} // namespace lighicall
