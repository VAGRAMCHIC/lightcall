#pragma once

#include "udp_socket.h"
#include "../../protocol/voice_protocol.h"

#include <atomic>
#include <thread>
#include <mutex>
#include <unordered_map>
#include <functional>
#include <vector>
#include <deque>
#include <chrono>
#include <cstdint>

namespace lighicall {

struct PeerStats {
    uint32_t packets_received = 0;
    uint32_t packets_lost     = 0;
    uint32_t packets_sent     = 0;
    uint16_t rtt_ms           = 0;
    uint16_t jitter_ms        = 0;
    uint16_t highest_seq      = 0;
    std::chrono::steady_clock::time_point last_seen;
};

class NetworkEngine {
public:
    // Called when a voice packet arrives and is ready for AudioEngine
    using VoicePacketCallback = std::function<void(const uint8_t* payload, size_t len,
                                                   uint16_t sequence, bool fec, bool dtx, bool marker)>;

    NetworkEngine();
    ~NetworkEngine();

    NetworkEngine(const NetworkEngine&) = delete;
    NetworkEngine& operator=(const NetworkEngine&) = delete;

    // Bind local UDP port (0 = ephemeral). Returns bound port or 0 on failure.
    uint16_t start(uint16_t local_port = 0);
    void stop();

    bool is_running() const { return running_.load(std::memory_order_relaxed); }

    // Add / remove peer (for group calls)
    void add_peer(const std::string& user_id, const Endpoint& endpoint);
    void remove_peer(const std::string& user_id);
    void clear_peers();

    // Send encoded voice packet to all current peers (or specific one)
    void send_voice(const uint8_t* payload, size_t len,
                    uint16_t sequence, uint8_t timestamp,
                    bool dtx, bool marker, bool fec = false);

    void send_voice_to(const std::string& user_id,
                       const uint8_t* payload, size_t len,
                       uint16_t sequence, uint8_t timestamp,
                       bool dtx, bool marker, bool fec = false);

    // Callbacks
    void set_voice_callback(VoicePacketCallback cb);

    // Stats
    PeerStats peer_stats(const std::string& user_id) const;
    std::vector<std::string> peer_ids() const;

    // Local endpoint (after start)
    Endpoint local_endpoint() const;

private:
    void recv_loop();
    void handle_packet(const uint8_t* data, size_t len, const Endpoint& from);
    void handle_voice(const voice::VoicePacket& pkt, const Endpoint& from);
    void handle_control(const uint8_t* data, size_t len, const Endpoint& from);

    void send_receiver_report(const std::string& user_id);
    void send_nack(const std::string& user_id, const std::vector<uint16_t>& missing);
    void send_ping(const std::string& user_id);
    void maybe_send_reports();

    // Sequence tracking per peer for loss detection
    struct PeerState {
        Endpoint   endpoint;
        PeerStats  stats;
        uint16_t   expected_seq = 0;
        bool       first_packet = true;
        std::deque<uint16_t> recent_missing; // for NACK
        std::chrono::steady_clock::time_point last_report;
        std::chrono::steady_clock::time_point last_ping;
        uint32_t   last_ping_token = 0;
        std::chrono::steady_clock::time_point ping_sent_at;
    };

    UdpSocket socket_;
    std::atomic<bool> running_{false};
    std::thread recv_thread_;

    mutable std::mutex peers_mutex_;
    std::unordered_map<std::string, PeerState> peers_;
    // Reverse map endpoint -> user_id for fast lookup
    std::unordered_map<std::string, std::string> endpoint_to_uid_; // "ip:port" -> uid

    VoicePacketCallback voice_cb_;

    uint8_t send_buf_[512];
    uint8_t recv_buf_[512];

    Endpoint local_ep_;
};

} // namespace lighicall
