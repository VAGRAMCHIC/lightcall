#include "voice_protocol.h"

namespace voice {

// ---------------------------------------------------------------------------
// Voice
// ---------------------------------------------------------------------------

size_t pack_voice_packet(const VoicePacket& pkt, uint8_t* out, size_t out_cap) {
    if (!out || out_cap < kVoiceHeaderSize + pkt.payload.size()) {
        return 0;
    }
    if (pkt.payload.size() > kMaxPayloadSize) {
        return 0;
    }

    uint8_t header = (kPacketTypeVoice << 6);
    if (pkt.fec)    header |= kFlagFEC;
    if (pkt.marker) header |= kFlagMarker;
    if (pkt.dtx)    header |= kFlagDTX;

    out[0] = header;
    out[1] = static_cast<uint8_t>(pkt.sequence >> 8);
    out[2] = static_cast<uint8_t>(pkt.sequence & 0xFF);
    out[3] = pkt.timestamp;

    if (!pkt.payload.empty()) {
        std::memcpy(out + kVoiceHeaderSize, pkt.payload.data(), pkt.payload.size());
    }

    return kVoiceHeaderSize + pkt.payload.size();
}

std::optional<VoicePacket> unpack_voice_packet(std::span<const uint8_t> data) {
    if (data.size() < kVoiceHeaderSize) {
        return std::nullopt;
    }

    const uint8_t header = data[0];
    const int type = (header >> 6) & 0x03;
    if (type != kPacketTypeVoice) {
        return std::nullopt;
    }

    VoicePacket pkt;
    pkt.sequence  = (static_cast<uint16_t>(data[1]) << 8) | data[2];
    pkt.timestamp = data[3];
    pkt.fec       = (header & kFlagFEC)    != 0;
    pkt.marker    = (header & kFlagMarker) != 0;
    pkt.dtx       = (header & kFlagDTX)    != 0;

    if (data.size() > kVoiceHeaderSize) {
        pkt.payload = data.subspan(kVoiceHeaderSize);
    }

    return pkt;
}

// ---------------------------------------------------------------------------
// Control helpers
// ---------------------------------------------------------------------------

static size_t pack_control_header(uint8_t subtype, uint8_t* out, size_t out_cap, size_t needed) {
    if (!out || out_cap < needed) return 0;
    out[0] = (kPacketTypeControl << 6);
    out[1] = subtype;
    return 2;
}

// ---------------------------------------------------------------------------
// Receiver Report
// ---------------------------------------------------------------------------

size_t pack_receiver_report(const ReceiverReport& rr, uint8_t* out, size_t out_cap) {
    constexpr size_t kSize = 2 + 8; // header + data
    if (pack_control_header(kControlReceiverReport, out, out_cap, kSize) == 0) {
        return 0;
    }

    out[2] = static_cast<uint8_t>(rr.highest_sequence >> 8);
    out[3] = static_cast<uint8_t>(rr.highest_sequence & 0xFF);
    out[4] = static_cast<uint8_t>(rr.packets_lost >> 8);
    out[5] = static_cast<uint8_t>(rr.packets_lost & 0xFF);
    out[6] = static_cast<uint8_t>(rr.jitter_ms >> 8);
    out[7] = static_cast<uint8_t>(rr.jitter_ms & 0xFF);
    out[8] = static_cast<uint8_t>(rr.rtt_ms >> 8);
    out[9] = static_cast<uint8_t>(rr.rtt_ms & 0xFF);

    return kSize;
}

std::optional<ReceiverReport> unpack_receiver_report(std::span<const uint8_t> data) {
    if (data.size() < 10) return std::nullopt;
    if (((data[0] >> 6) & 0x03) != kPacketTypeControl) return std::nullopt;
    if (data[1] != kControlReceiverReport) return std::nullopt;

    ReceiverReport rr;
    rr.highest_sequence = (static_cast<uint16_t>(data[2]) << 8) | data[3];
    rr.packets_lost     = (static_cast<uint16_t>(data[4]) << 8) | data[5];
    rr.jitter_ms        = (static_cast<uint16_t>(data[6]) << 8) | data[7];
    rr.rtt_ms           = (static_cast<uint16_t>(data[8]) << 8) | data[9];
    return rr;
}

// ---------------------------------------------------------------------------
// NACK
// ---------------------------------------------------------------------------

size_t pack_nack(const Nack& nack, uint8_t* out, size_t out_cap) {
    if (nack.count == 0 || nack.count > kMaxNackSeqs) return 0;

    const size_t kSize = 2 + 1 + nack.count * 2;
    if (pack_control_header(kControlNack, out, out_cap, kSize) == 0) {
        return 0;
    }

    out[2] = nack.count;
    for (uint8_t i = 0; i < nack.count; ++i) {
        out[3 + i * 2]     = static_cast<uint8_t>(nack.sequences[i] >> 8);
        out[3 + i * 2 + 1] = static_cast<uint8_t>(nack.sequences[i] & 0xFF);
    }
    return kSize;
}

std::optional<Nack> unpack_nack(std::span<const uint8_t> data) {
    if (data.size() < 3) return std::nullopt;
    if (((data[0] >> 6) & 0x03) != kPacketTypeControl) return std::nullopt;
    if (data[1] != kControlNack) return std::nullopt;

    const uint8_t count = data[2];
    if (count == 0 || count > kMaxNackSeqs) return std::nullopt;
    if (data.size() < static_cast<size_t>(3 + count * 2)) return std::nullopt;

    Nack nack;
    nack.count = count;
    for (uint8_t i = 0; i < count; ++i) {
        nack.sequences[i] = (static_cast<uint16_t>(data[3 + i * 2]) << 8) | data[3 + i * 2 + 1];
    }
    return nack;
}

// ---------------------------------------------------------------------------
// Ping / Pong
// ---------------------------------------------------------------------------

static size_t pack_ping_pong(uint8_t subtype, const PingPong& pp, uint8_t* out, size_t out_cap) {
    constexpr size_t kSize = 2 + 4;
    if (pack_control_header(subtype, out, out_cap, kSize) == 0) {
        return 0;
    }
    out[2] = static_cast<uint8_t>(pp.token >> 24);
    out[3] = static_cast<uint8_t>(pp.token >> 16);
    out[4] = static_cast<uint8_t>(pp.token >> 8);
    out[5] = static_cast<uint8_t>(pp.token & 0xFF);
    return kSize;
}

size_t pack_ping(const PingPong& pp, uint8_t* out, size_t out_cap) {
    return pack_ping_pong(kControlPing, pp, out, out_cap);
}

size_t pack_pong(const PingPong& pp, uint8_t* out, size_t out_cap) {
    return pack_ping_pong(kControlPong, pp, out, out_cap);
}

static std::optional<PingPong> unpack_ping_pong(uint8_t expected_subtype, std::span<const uint8_t> data) {
    if (data.size() < 6) return std::nullopt;
    if (((data[0] >> 6) & 0x03) != kPacketTypeControl) return std::nullopt;
    if (data[1] != expected_subtype) return std::nullopt;

    PingPong pp;
    pp.token = (static_cast<uint32_t>(data[2]) << 24) |
               (static_cast<uint32_t>(data[3]) << 16) |
               (static_cast<uint32_t>(data[4]) << 8)  |
               (static_cast<uint32_t>(data[5]));
    return pp;
}

std::optional<PingPong> unpack_ping(std::span<const uint8_t> data) {
    return unpack_ping_pong(kControlPing, data);
}

std::optional<PingPong> unpack_pong(std::span<const uint8_t> data) {
    return unpack_ping_pong(kControlPong, data);
}

} // namespace voice
