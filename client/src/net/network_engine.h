#pragma once

#include "udp_socket.h"
#include "voice_protocol.h"

#include <atomic>
#include <thread>
#include <mutex>
#include <unordered_map>
#include <functional>
#include <vector>
#include <deque>
#include <chrono>
#include <cstdint>
#include <optional>

namespace lighicall {

struct PeerStats {
    uint32_t packets_received = 0;
    uint32_t packets_lost     = 0;
    uint32_t packets_sent     = 0;
    uint16_t rtt_ms           = 0;
    uint16_t jitter_ms        = 0;
    uint16_t highest_seq      = 0;
    // Last remote report about OUR sending quality
    uint16_t remote_lost      = 0;
    uint16_t remote_jitter_ms = 0;
    uint16_t remote_rtt_ms    = 0;
    std::chrono::steady_clock::time_point last_seen;
};

class NetworkEngine {
public:
    using VoicePacketCallback = std::function<void(const uint8_t* payload, size_t len,
                                                   uint16_t sequence, bool fec, bool dtx, bool marker)>;

    // Fired when a peer sends us a Receiver Report about the stream we send them.
    // lost_delta / expected_delta approximate recent interval; rtt_ms from report or local.
    using ReceiverReportCallback = std::function<void(const std::string& peer_id,
                                                      uint16_t lost_delta,
                                                      uint16_t expected_delta,
                                                      uint16_t rtt_ms)>;

    NetworkEngine();
    ~NetworkEngine();

    NetworkEngine(const NetworkEngine&) = delete;
    NetworkEngine& operator=(const NetworkEngine&) = delete;

    uint16_t start(uint16_t local_port = 0);
    void stop();

    bool is_running() const { return running_.load(std::memory_order_relaxed); }

    void add_peer(const std::string& user_id, const Endpoint& endpoint);
    void remove_peer(const std::string& user_id);
    void clear_peers();

    void send_voice(const uint8_t* payload, size_t len,
                    uint16_t sequence, uint8_t timestamp,
                    bool dtx, bool marker, bool fec = false);

    void send_voice_to(const std::string& user_id,
                       const uint8_t* payload, size_t len,
                       uint16_t sequence, uint8_t timestamp,
                       bool dtx, bool marker, bool fec = false);

    void set_voice_callback(VoicePacketCallback cb);
    void set_receiver_report_callback(ReceiverReportCallback cb);

    PeerStats peer_stats(const std::string& user_id) const;
    std::vector<std::string> peer_ids() const;
    Endpoint local_endpoint() const;

    // STUN on the voice socket. Returns public ip:port or nullopt.
    std::optional<Endpoint> discover_public_address(
        const std::string& stun_host = "stun.l.google.com",
        uint16_t stun_port = 19302);

    Endpoint public_endpoint() const;

    // Aggregate worst-case remote loss/rtt across peers (for single encoder adaptation)
    void aggregate_remote_quality(uint16_t& lost_delta, uint16_t& expected_delta, uint16_t& rtt_ms) const;

private:
    void recv_loop();
    void handle_packet(const uint8_t* data, size_t len, const Endpoint& from);
    void handle_voice(const voice::VoicePacket& pkt, const Endpoint& from);
    void handle_control(const uint8_t* data, size_t len, const Endpoint& from);

    void send_receiver_report(const std::string& user_id);
    void send_nack(const std::string& user_id, const std::vector<uint16_t>& missing);
    void send_ping(const std::string& user_id);
    void maybe_send_reports();

    struct PeerState {
        Endpoint   endpoint;
        PeerStats  stats;
        uint16_t   expected_seq = 0;
        bool       first_packet = true;
        std::deque<uint16_t> recent_missing;

        // Period counters for RR we send
        uint32_t period_received = 0;
        uint32_t period_lost     = 0;
        uint16_t period_base_seq = 0;

        // Last remote RR (about our stream)
        uint16_t last_remote_highest = 0;
        uint16_t last_remote_lost_acc = 0;
        uint16_t last_lost_delta = 0;
        uint16_t last_expected_delta = 0;

        std::chrono::steady_clock::time_point last_report;
        std::chrono::steady_clock::time_point last_ping;
        uint32_t last_ping_token = 0;
        std::chrono::steady_clock::time_point ping_sent_at;
    };

    UdpSocket socket_;
    std::atomic<bool> running_{false};
    std::thread recv_thread_;

    mutable std::mutex peers_mutex_;
    std::unordered_map<std::string, PeerState> peers_;
    std::unordered_map<std::string, std::string> endpoint_to_uid_;

    VoicePacketCallback voice_cb_;
    ReceiverReportCallback rr_cb_;

    uint8_t send_buf_[512];
    uint8_t recv_buf_[512];

    Endpoint local_ep_;
    Endpoint public_ep_;
    std::atomic<bool> stun_lock_{false};
};

} // namespace lighicall
