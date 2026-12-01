#pragma once

#include <cstdint>
#include <vector>
#include <optional>
#include <deque>
#include <mutex>

namespace lighicall {

// Packet-level jitter buffer for 20ms Opus frames.
// Stores encoded payloads ordered by sequence; pops in order with PLC holes.
class JitterBuffer {
public:
    static constexpr int kFrameMs = 20;

    explicit JitterBuffer(int target_ms = 60, int max_ms = 200);

    // Push a received packet (encoded Opus payload).
    // Returns false if packet is too late / duplicate and was dropped.
    bool push(uint16_t sequence, const uint8_t* data, size_t len, bool fec);

    // Pop next packet in sequence order.
    // - has_packet=true  → use payload
    // - has_packet=false → missing, caller should run PLC
    // Returns false if buffer is still prebuffering (not enough depth yet).
    struct PopResult {
        bool ready = false;       // false = still prebuffering, output silence
        bool has_packet = false;  // true = payload valid
        bool fec = false;
        uint16_t sequence = 0;
        std::vector<uint8_t> payload;
    };
    PopResult pop();

    void reset();

    int target_ms() const { return target_ms_; }
    int size_ms() const;
    uint32_t dropped_late() const { return dropped_late_; }
    uint32_t dropped_dup()  const { return dropped_dup_; }
    uint32_t plc_frames()   const { return plc_frames_; }

private:
    struct Node {
        uint16_t sequence = 0;
        bool fec = false;
        std::vector<uint8_t> payload;
    };

    static int16_t seq_diff(uint16_t a, uint16_t b) {
        return static_cast<int16_t>(a - b);
    }

    int target_ms_;
    int max_ms_;
    int max_packets_;

    std::deque<Node> queue_; // sorted by sequence
    bool started_ = false;
    bool playing_ = false;
    uint16_t next_seq_ = 0;

    uint32_t dropped_late_ = 0;
    uint32_t dropped_dup_  = 0;
    uint32_t plc_frames_   = 0;

    mutable std::mutex mu_;
};

} // namespace lighicall
