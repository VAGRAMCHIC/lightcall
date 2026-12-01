#pragma once

#include <cstdint>
#include <vector>
#include <optional>
#include <span>
#include <memory>

struct OpusEncoder;
struct OpusDecoder;

namespace lighicall {

class OpusCodec {
public:
    static constexpr int kSampleRate     = 48000;
    static constexpr int kChannels       = 1;
    static constexpr int kFrameSizeMs    = 20;
    static constexpr int kFrameSamples   = kSampleRate * kFrameSizeMs / 1000; // 960

    OpusCodec();
    ~OpusCodec();

    OpusCodec(const OpusCodec&) = delete;
    OpusCodec& operator=(const OpusCodec&) = delete;

    bool init(int bitrate_bps = 32000);

    // Encode one frame (exactly kFrameSamples of int16 mono)
    // Returns encoded bytes or empty vector on error
    std::vector<uint8_t> encode(const int16_t* pcm);

    // Decode one Opus packet into PCM
    // Returns number of samples written (normally kFrameSamples) or 0 on error
    // If fec == true, tries to decode with in-band FEC using previous packet loss
    size_t decode(std::span<const uint8_t> data, int16_t* out_pcm, bool fec = false);

    // Generate PLC (packet loss concealment) frame
    size_t decode_plc(int16_t* out_pcm);

    void set_bitrate(int bitrate_bps);
    int  bitrate() const { return bitrate_; }

private:
    OpusEncoder* encoder_ = nullptr;
    OpusDecoder* decoder_ = nullptr;
    int bitrate_ = 32000;
};

} // namespace lighicall
