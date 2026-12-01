#pragma once

#include <cstdint>
#include <cstring>
#include <vector>
#include <optional>
#include <span>

namespace voice {

// ---------------------------------------------------------------------------
// Constants
// ---------------------------------------------------------------------------

constexpr uint8_t kPacketTypeVoice   = 0x00;
constexpr uint8_t kPacketTypeControl = 0x01;

// Voice flags (bits inside header)
constexpr uint8_t kFlagFEC    = 1 << 5;
constexpr uint8_t kFlagMarker = 1 << 4;
constexpr uint8_t kFlagDTX    = 1 << 3;

// Control subtypes
constexpr uint8_t kControlReceiverReport = 0x01;
constexpr uint8_t kControlNack           = 0x02;
constexpr uint8_t kControlPing           = 0x03;
constexpr uint8_t kControlPong           = 0x04;

constexpr size_t kVoiceHeaderSize   = 4;
constexpr size_t kMaxNackSeqs       = 32;
constexpr size_t kMaxPayloadSize    = 400; // safe upper bound for Opus 20ms

// ---------------------------------------------------------------------------
// Voice packet
// ---------------------------------------------------------------------------

struct VoicePacket {
    uint16_t sequence  = 0;
    uint8_t  timestamp = 0;   // in 20ms units
    bool     fec       = false;
    bool     marker    = false;
    bool     dtx       = false;
    std::span<const uint8_t> payload;
};

// ---------------------------------------------------------------------------
// Control packets
// ---------------------------------------------------------------------------

struct ReceiverReport {
    uint16_t highest_sequence = 0;
    uint16_t packets_lost     = 0;
    uint16_t jitter_ms        = 0;
    uint16_t rtt_ms           = 0;
};

struct Nack {
    uint8_t  count = 0;
    uint16_t sequences[kMaxNackSeqs]{};
};

struct PingPong {
    uint32_t token = 0; // opaque value to match ping/pong
};

// ---------------------------------------------------------------------------
// Packing / Unpacking
// ---------------------------------------------------------------------------

// Returns number of bytes written. Returns 0 on error.
size_t pack_voice_packet(const VoicePacket& pkt, uint8_t* out, size_t out_cap);

// Returns nullopt on error / truncated packet
std::optional<VoicePacket> unpack_voice_packet(std::span<const uint8_t> data);

// Control packets
size_t pack_receiver_report(const ReceiverReport& rr, uint8_t* out, size_t out_cap);
size_t pack_nack(const Nack& nack, uint8_t* out, size_t out_cap);
size_t pack_ping(const PingPong& pp, uint8_t* out, size_t out_cap);
size_t pack_pong(const PingPong& pp, uint8_t* out, size_t out_cap);

std::optional<ReceiverReport> unpack_receiver_report(std::span<const uint8_t> data);
std::optional<Nack>           unpack_nack(std::span<const uint8_t> data);
std::optional<PingPong>       unpack_ping(std::span<const uint8_t> data);
std::optional<PingPong>       unpack_pong(std::span<const uint8_t> data);

// Helper: returns packet type (high 2 bits of first byte) or -1 if empty
inline int get_packet_type(std::span<const uint8_t> data) {
    if (data.empty()) return -1;
    return (data[0] >> 6) & 0x03;
}

} // namespace voice
