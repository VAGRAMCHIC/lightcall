#include "network_engine.h"
#include "stun_client.h"

#include <iostream>
#include <cstring>
#include <algorithm>
#include <sstream>

namespace lighicall {

namespace {
    std::string endpoint_key(const Endpoint& ep) {
        return ep.ip + ":" + std::to_string(ep.port);
    }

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

    local_ep_.ip   = "0.0.0.0";
    local_ep_.port = bound;

    running_.store(true);
    recv_thread_ = std::thread(&NetworkEngine::recv_loop, this);
    return bound;
}

void NetworkEngine::stop() {
    if (!running_.exchange(false)) return;
    socket_.close();
    if (recv_thread_.joinable()) recv_thread_.join();
    clear_peers();
}

void NetworkEngine::set_voice_callback(VoicePacketCallback cb) {
    voice_cb_ = std::move(cb);
}

void NetworkEngine::set_receiver_report_callback(ReceiverReportCallback cb) {
    rr_cb_ = std::move(cb);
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
    for (const auto& [uid, _] : peers_) ids.push_back(uid);
    return ids;
}

PeerStats NetworkEngine::peer_stats(const std::string& user_id) const {
    std::lock_guard lock(peers_mutex_);
    auto it = peers_.find(user_id);
    if (it == peers_.end()) return {};
    return it->second.stats;
}

void NetworkEngine::aggregate_remote_quality(uint16_t& lost_delta,
                                            uint16_t& expected_delta,
                                            uint16_t& rtt_ms) const {
    std::lock_guard lock(peers_mutex_);
    lost_delta = 0;
    expected_delta = 0;
    rtt_ms = 0;
    for (const auto& [_, peer] : peers_) {
        lost_delta = std::max(lost_delta, peer.last_lost_delta);
        expected_delta = std::max(expected_delta, peer.last_expected_delta);
        rtt_ms = std::max(rtt_ms, std::max(peer.stats.rtt_ms, peer.stats.remote_rtt_ms));
    }
    if (expected_delta == 0 && lost_delta > 0) {
        expected_delta = static_cast<uint16_t>(lost_delta + 20); // rough
    }
}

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
        if (written > 0 && socket_.send_to(send_buf_, written, peer.endpoint)) {
            peer.stats.packets_sent++;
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
    if (written > 0 && socket_.send_to(send_buf_, written, it->second.endpoint)) {
        it->second.stats.packets_sent++;
    }
}

void NetworkEngine::send_receiver_report(const std::string& user_id) {
    auto it = peers_.find(user_id);
    if (it == peers_.end()) return;

    PeerState& peer = it->second;
    voice::ReceiverReport rr;
    rr.highest_sequence = peer.stats.highest_seq;
    rr.packets_lost     = static_cast<uint16_t>(std::min<uint32_t>(peer.period_lost, 65535));
    rr.jitter_ms        = peer.stats.jitter_ms;
    rr.rtt_ms           = peer.stats.rtt_ms;

    const size_t written = voice::pack_receiver_report(rr, send_buf_, sizeof(send_buf_));
    if (written > 0) {
        socket_.send_to(send_buf_, written, peer.endpoint);
    }

    // reset period counters after sending
    peer.period_lost = 0;
    peer.period_received = 0;
}

void NetworkEngine::send_nack(const std::string& user_id, const std::vector<uint16_t>& missing) {
    auto it = peers_.find(user_id);
    if (it == peers_.end() || missing.empty()) return;
    voice::Nack nack;
    nack.count = static_cast<uint8_t>(std::min<size_t>(missing.size(), voice::kMaxNackSeqs));
    for (uint8_t i = 0; i < nack.count; ++i) nack.sequences[i] = missing[i];
    const size_t written = voice::pack_nack(nack, send_buf_, sizeof(send_buf_));
    if (written > 0) socket_.send_to(send_buf_, written, it->second.endpoint);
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

void NetworkEngine::recv_loop() {
    while (running_.load(std::memory_order_relaxed)) {
        if (stun_lock_.load(std::memory_order_acquire)) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            continue;
        }
        Endpoint from;
        const int n = socket_.recv_from(recv_buf_, sizeof(recv_buf_), from);
        if (n > 0) {
            handle_packet(recv_buf_, static_cast<size_t>(n), from);
        } else {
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
        if (pkt) handle_voice(*pkt, from);
    } else if (ptype == voice::kPacketTypeControl) {
        handle_control(data, len, from);
    }
}

void NetworkEngine::handle_voice(const voice::VoicePacket& pkt, const Endpoint& from) {
    std::string uid;
    {
        std::lock_guard lock(peers_mutex_);
        auto it = endpoint_to_uid_.find(endpoint_key(from));
        if (it == endpoint_to_uid_.end()) return;
        uid = it->second;

        PeerState& peer = peers_[uid];
        peer.stats.last_seen = std::chrono::steady_clock::now();
        peer.stats.packets_received++;
        peer.period_received++;

        if (peer.first_packet) {
            peer.expected_seq = pkt.sequence + 1;
            peer.stats.highest_seq = pkt.sequence;
            peer.first_packet = false;
        } else {
            const int16_t diff = seq_diff(pkt.sequence, peer.expected_seq);
            if (diff == 0) {
                peer.expected_seq = pkt.sequence + 1;
            } else if (diff > 0) {
                peer.stats.packets_lost += static_cast<uint32_t>(diff);
                peer.period_lost += static_cast<uint32_t>(diff);
                for (int16_t i = 0; i < diff && peer.recent_missing.size() < 32; ++i) {
                    peer.recent_missing.push_back(static_cast<uint16_t>(peer.expected_seq + i));
                }
                peer.expected_seq = pkt.sequence + 1;
            }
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
    std::string uid;
    ReceiverReportCallback rr_copy;
    uint16_t lost_delta = 0, expected_delta = 0, rtt = 0;

    {
        std::lock_guard lock(peers_mutex_);
        auto it = endpoint_to_uid_.find(endpoint_key(from));
        if (it == endpoint_to_uid_.end()) return;
        uid = it->second;
        PeerState& peer = peers_[uid];
        peer.stats.last_seen = std::chrono::steady_clock::now();

        if (auto rr = voice::unpack_receiver_report({data, len})) {
            // Remote view of OUR stream
            peer.stats.remote_lost = rr->packets_lost;
            peer.stats.remote_jitter_ms = rr->jitter_ms;
            peer.stats.remote_rtt_ms = rr->rtt_ms;

            // Approximate expected from highest-seq growth
            uint16_t expected = 50; // ~1s of 20ms frames
            if (peer.last_remote_highest != 0) {
                const int16_t d = seq_diff(rr->highest_sequence, peer.last_remote_highest);
                if (d > 0) expected = static_cast<uint16_t>(d);
            }
            uint16_t lost = rr->packets_lost; // period lost as we send period counters
            // Prefer delta of cumulative if peer sent cumulative — our sender uses period.
            peer.last_lost_delta = lost;
            peer.last_expected_delta = expected;
            peer.last_remote_highest = rr->highest_sequence;
            peer.last_remote_lost_acc = rr->packets_lost;

            lost_delta = lost;
            expected_delta = expected;
            rtt = std::max(rr->rtt_ms, peer.stats.rtt_ms);
            rr_copy = rr_cb_;
            // fall through to callback outside lock
        } else if (auto nack = voice::unpack_nack({data, len})) {
            (void)nack; // retransmit not implemented yet
            return;
        } else if (auto ping = voice::unpack_ping({data, len})) {
            voice::PingPong pong;
            pong.token = ping->token;
            const size_t written = voice::pack_pong(pong, send_buf_, sizeof(send_buf_));
            if (written > 0) socket_.send_to(send_buf_, written, from);
            return;
        } else if (auto pong = voice::unpack_pong({data, len})) {
            if (pong->token == peer.last_ping_token) {
                const auto now = std::chrono::steady_clock::now();
                const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                    now - peer.ping_sent_at).count();
                if (ms >= 0 && ms < 10000) {
                    peer.stats.rtt_ms = static_cast<uint16_t>(ms);
                }
            }
            return;
        } else {
            return;
        }
    }

    if (rr_copy) {
        rr_copy(uid, lost_delta, expected_delta, rtt);
    }
}

void NetworkEngine::maybe_send_reports() {
    const auto now = std::chrono::steady_clock::now();
    std::lock_guard lock(peers_mutex_);
    for (auto& [uid, peer] : peers_) {
        if (now - peer.last_report > std::chrono::seconds(1)) {
            send_receiver_report(uid);
            peer.last_report = now;
            if (!peer.recent_missing.empty()) {
                std::vector<uint16_t> missing(peer.recent_missing.begin(),
                                              peer.recent_missing.end());
                send_nack(uid, missing);
                peer.recent_missing.clear();
            }
        }
        if (now - peer.last_ping > std::chrono::seconds(2)) {
            send_ping(uid);
            peer.last_ping = now;
        }
    }
}


std::optional<Endpoint> NetworkEngine::discover_public_address(const std::string& stun_host,
                                                               uint16_t stun_port) {
    if (!running_.load(std::memory_order_relaxed) && !socket_.is_open()) {
        return std::nullopt;
    }

    // Pause recv_loop so it does not consume the STUN response
    stun_lock_.store(true, std::memory_order_release);
    std::this_thread::sleep_for(std::chrono::milliseconds(30));

    auto r = StunClient::query(socket_, stun_host, stun_port, 1500);

    stun_lock_.store(false, std::memory_order_release);

    if (!r) return std::nullopt;
    Endpoint ep;
    ep.ip = r->ip;
    ep.port = r->port;
    public_ep_ = ep;
    return ep;
}

Endpoint NetworkEngine::public_endpoint() const {
    return public_ep_;
}

} // namespace lighicall
