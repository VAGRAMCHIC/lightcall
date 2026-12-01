#include "network_engine.h"

#include <iostream>
#include <cstring>
#include <algorithm>
#include <sstream>

namespace lighicall {

namespace {
    std::string endpoint_key(const Endpoint& ep) {
        return ep.ip + ":" + std::to_string(ep.port);
    }

    // Sequence difference with wrap-around (16-bit)
    int16_t seq_diff(uint16_t a, uint16_t b) {
        return static_cast<int16_t>(a - b);
    }
}

NetworkEngine::NetworkEngine() = default;

NetworkEngine::~NetworkEngine() {
    stop();
}

uint16_t NetworkEngine::start(uint16_t local_port) {
    if (running_.load()) return local_ep_.port;

    const uint16_t bound = socket_.bind(local_port);
    if (bound == 0) {
        std::cerr << "[NetworkEngine] Failed to bind UDP socket\n";
        return 0;
    }

    socket_.set_nonblocking(true);
    socket_.set_reuseaddr(true);

    local_ep_.ip   = "0.0.0.0"; // actual local IP resolved later if needed
    local_ep_.port = bound;

    running_.store(true);
    recv_thread_ = std::thread(&NetworkEngine::recv_loop, this);

    return bound;
}

void NetworkEngine::stop() {
    if (!running_.exchange(false)) return;

    socket_.close();

    if (recv_thread_.joinable()) {
        recv_thread_.join();
    }

    clear_peers();
}

void NetworkEngine::set_voice_callback(VoicePacketCallback cb) {
    voice_cb_ = std::move(cb);
}

Endpoint NetworkEngine::local_endpoint() const {
    return local_ep_;
}

void NetworkEngine::add_peer(const std::string& user_id, const Endpoint& endpoint) {
    if (!endpoint.valid()) return;

    std::lock_guard lock(peers_mutex_);
    PeerState state;
    state.endpoint = endpoint;
    state.stats.last_seen = std::chrono::steady_clock::now();
    state.last_report = state.stats.last_seen;
    state.last_ping   = state.stats.last_seen;

    peers_[user_id] = std::move(state);
    endpoint_to_uid_[endpoint_key(endpoint)] = user_id;
}

void NetworkEngine::remove_peer(const std::string& user_id) {
    std::lock_guard lock(peers_mutex_);
    auto it = peers_.find(user_id);
    if (it != peers_.end()) {
        endpoint_to_uid_.erase(endpoint_key(it->second.endpoint));
        peers_.erase(it);
    }
}

void NetworkEngine::clear_peers() {
    std::lock_guard lock(peers_mutex_);
    peers_.clear();
    endpoint_to_uid_.clear();
}

std::vector<std::string> NetworkEngine::peer_ids() const {
    std::lock_guard lock(peers_mutex_);
    std::vector<std::string> ids;
    ids.reserve(peers_.size());
    for (const auto& [uid, _] : peers_) {
        ids.push_back(uid);
    }
    return ids;
}

PeerStats NetworkEngine::peer_stats(const std::string& user_id) const {
    std::lock_guard lock(peers_mutex_);
    auto it = peers_.find(user_id);
    if (it == peers_.end()) return {};
    return it->second.stats;
}

// -------------------- Sending --------------------

void NetworkEngine::send_voice(const uint8_t* payload, size_t len,
                               uint16_t sequence, uint8_t timestamp,
                               bool dtx, bool marker, bool fec) {
    std::lock_guard lock(peers_mutex_);
    for (auto& [uid, peer] : peers_) {
        voice::VoicePacket pkt;
        pkt.sequence  = sequence;
        pkt.timestamp = timestamp;
        pkt.fec       = fec;
        pkt.marker    = marker;
        pkt.dtx       = dtx;
        pkt.payload   = {payload, len};

        const size_t written = voice::pack_voice_packet(pkt, send_buf_, sizeof(send_buf_));
        if (written > 0) {
            if (socket_.send_to(send_buf_, written, peer.endpoint)) {
                peer.stats.packets_sent++;
            }
        }
    }
}

void NetworkEngine::send_voice_to(const std::string& user_id,
                                  const uint8_t* payload, size_t len,
                                  uint16_t sequence, uint8_t timestamp,
                                  bool dtx, bool marker, bool fec) {
    std::lock_guard lock(peers_mutex_);
    auto it = peers_.find(user_id);
    if (it == peers_.end()) return;

    voice::VoicePacket pkt;
    pkt.sequence  = sequence;
    pkt.timestamp = timestamp;
    pkt.fec       = fec;
    pkt.marker    = marker;
    pkt.dtx       = dtx;
    pkt.payload   = {payload, len};

    const size_t written = voice::pack_voice_packet(pkt, send_buf_, sizeof(send_buf_));
    if (written > 0) {
        if (socket_.send_to(send_buf_, written, it->second.endpoint)) {
            it->second.stats.packets_sent++;
        }
    }
}

void NetworkEngine::send_receiver_report(const std::string& user_id) {
    // Assumes peers_mutex_ is already locked
    auto it = peers_.find(user_id);
    if (it == peers_.end()) return;

    voice::ReceiverReport rr;
    rr.highest_sequence = it->second.stats.highest_seq;
    rr.packets_lost     = static_cast<uint16_t>(std::min<uint32_t>(it->second.stats.packets_lost, 65535));
    rr.jitter_ms        = it->second.stats.jitter_ms;
    rr.rtt_ms           = it->second.stats.rtt_ms;

    const size_t written = voice::pack_receiver_report(rr, send_buf_, sizeof(send_buf_));
    if (written > 0) {
        socket_.send_to(send_buf_, written, it->second.endpoint);
    }
}

void NetworkEngine::send_nack(const std::string& user_id, const std::vector<uint16_t>& missing) {
    auto it = peers_.find(user_id);
    if (it == peers_.end() || missing.empty()) return;

    voice::Nack nack;
    nack.count = static_cast<uint8_t>(std::min<size_t>(missing.size(), voice::kMaxNackSeqs));
    for (uint8_t i = 0; i < nack.count; ++i) {
        nack.sequences[i] = missing[i];
    }

    const size_t written = voice::pack_nack(nack, send_buf_, sizeof(send_buf_));
    if (written > 0) {
        socket_.send_to(send_buf_, written, it->second.endpoint);
    }
}

void NetworkEngine::send_ping(const std::string& user_id) {
    auto it = peers_.find(user_id);
    if (it == peers_.end()) return;

    voice::PingPong pp;
    pp.token = static_cast<uint32_t>(
        std::chrono::steady_clock::now().time_since_epoch().count() & 0xFFFFFFFFu);

    const size_t written = voice::pack_ping(pp, send_buf_, sizeof(send_buf_));
    if (written > 0 && socket_.send_to(send_buf_, written, it->second.endpoint)) {
        it->second.last_ping_token = pp.token;
        it->second.ping_sent_at = std::chrono::steady_clock::now();
    }
}

// -------------------- Receiving --------------------

void NetworkEngine::recv_loop() {
    while (running_.load(std::memory_order_relaxed)) {
        Endpoint from;
        const int n = socket_.recv_from(recv_buf_, sizeof(recv_buf_), from);

        if (n > 0) {
            handle_packet(recv_buf_, static_cast<size_t>(n), from);
        } else {
            // No data — small sleep to avoid busy-loop
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }

        maybe_send_reports();
    }
}

void NetworkEngine::handle_packet(const uint8_t* data, size_t len, const Endpoint& from) {
    if (len == 0) return;

    const int ptype = voice::get_packet_type({data, len});
    if (ptype == voice::kPacketTypeVoice) {
        auto pkt = voice::unpack_voice_packet({data, len});
        if (pkt) {
            handle_voice(*pkt, from);
        }
    } else if (ptype == voice::kPacketTypeControl) {
        handle_control(data, len, from);
    }
}

void NetworkEngine::handle_voice(const voice::VoicePacket& pkt, const Endpoint& from) {
    std::string uid;
    {
        std::lock_guard lock(peers_mutex_);
        auto it = endpoint_to_uid_.find(endpoint_key(from));
        if (it == endpoint_to_uid_.end()) {
            // Unknown peer — ignore for now (can be changed later)
            return;
        }
        uid = it->second;

        PeerState& peer = peers_[uid];
        peer.stats.last_seen = std::chrono::steady_clock::now();
        peer.stats.packets_received++;

        // Loss detection
        if (peer.first_packet) {
            peer.expected_seq = pkt.sequence + 1;
            peer.stats.highest_seq = pkt.sequence;
            peer.first_packet = false;
        } else {
            const int16_t diff = seq_diff(pkt.sequence, peer.expected_seq);
            if (diff == 0) {
                // In order
                peer.expected_seq = pkt.sequence + 1;
            } else if (diff > 0) {
                // Jump forward — missing packets
                peer.stats.packets_lost += static_cast<uint32_t>(diff);
                // Collect for NACK (limit)
                for (int16_t i = 0; i < diff && peer.recent_missing.size() < 32; ++i) {
                    peer.recent_missing.push_back(static_cast<uint16_t>(peer.expected_seq + i));
                }
                peer.expected_seq = pkt.sequence + 1;
            }
            // diff < 0 → late / duplicate, ignore for loss counting

            if (seq_diff(pkt.sequence, peer.stats.highest_seq) > 0) {
                peer.stats.highest_seq = pkt.sequence;
            }
        }
    }

    if (voice_cb_ && !pkt.payload.empty()) {
        voice_cb_(pkt.payload.data(), pkt.payload.size(),
                  pkt.sequence, pkt.fec, pkt.dtx, pkt.marker);
    }
}

void NetworkEngine::handle_control(const uint8_t* data, size_t len, const Endpoint& from) {
    std::lock_guard lock(peers_mutex_);
    auto it = endpoint_to_uid_.find(endpoint_key(from));
    if (it == endpoint_to_uid_.end()) return;

    const std::string& uid = it->second;
    PeerState& peer = peers_[uid];
    peer.stats.last_seen = std::chrono::steady_clock::now();

    // Try Receiver Report
    if (auto rr = voice::unpack_receiver_report({data, len})) {
        // We can use remote report later for adaptation
        (void)rr;
        return;
    }

    // NACK — remote asks us to retransmit (we don't keep history yet, so ignore for now)
    if (auto nack = voice::unpack_nack({data, len})) {
        (void)nack;
        return;
    }

    // Ping → answer with Pong
    if (auto ping = voice::unpack_ping({data, len})) {
        voice::PingPong pong;
        pong.token = ping->token;
        const size_t written = voice::pack_pong(pong, send_buf_, sizeof(send_buf_));
        if (written > 0) {
            socket_.send_to(send_buf_, written, from);
        }
        return;
    }

    // Pong → calculate RTT
    if (auto pong = voice::unpack_pong({data, len})) {
        if (pong->token == peer.last_ping_token) {
            const auto now = std::chrono::steady_clock::now();
            const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                now - peer.ping_sent_at).count();
            if (ms >= 0 && ms < 10000) {
                peer.stats.rtt_ms = static_cast<uint16_t>(ms);
            }
        }
    }
}

void NetworkEngine::maybe_send_reports() {
    const auto now = std::chrono::steady_clock::now();

    std::lock_guard lock(peers_mutex_);
    for (auto& [uid, peer] : peers_) {
        // Receiver Report every 1 second
        if (now - peer.last_report > std::chrono::seconds(1)) {
            send_receiver_report(uid);
            peer.last_report = now;

            // Send NACK if we have missing packets
            if (!peer.recent_missing.empty()) {
                std::vector<uint16_t> missing(peer.recent_missing.begin(),
                                              peer.recent_missing.end());
                send_nack(uid, missing);
                peer.recent_missing.clear();
            }
        }

        // Ping every 2 seconds for RTT
        if (now - peer.last_ping > std::chrono::seconds(2)) {
            send_ping(uid);
            peer.last_ping = now;
        }
    }
}

} // namespace lighicall
