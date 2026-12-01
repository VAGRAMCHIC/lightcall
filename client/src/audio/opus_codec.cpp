#include "opus_codec.h"
#include <opus/opus.h>
#include <cstring>

namespace lighicall {

OpusCodec::OpusCodec() = default;

OpusCodec::~OpusCodec() {
    if (encoder_) {
        opus_encoder_destroy(encoder_);
        encoder_ = nullptr;
    }
    if (decoder_) {
        opus_decoder_destroy(decoder_);
        decoder_ = nullptr;
    }
}

bool OpusCodec::init(int bitrate_bps) {
    int err = OPUS_OK;

    encoder_ = opus_encoder_create(kSampleRate, kChannels, OPUS_APPLICATION_VOIP, &err);
    if (err != OPUS_OK || !encoder_) {
        return false;
    }

    decoder_ = opus_decoder_create(kSampleRate, kChannels, &err);
    if (err != OPUS_OK || !decoder_) {
        opus_encoder_destroy(encoder_);
        encoder_ = nullptr;
        return false;
    }

    bitrate_ = bitrate_bps;
    opus_encoder_ctl(encoder_, OPUS_SET_BITRATE(bitrate_));
    opus_encoder_ctl(encoder_, OPUS_SET_COMPLEXITY(5));          // 0..10, 5 = good balance
    opus_encoder_ctl(encoder_, OPUS_SET_SIGNAL(OPUS_SIGNAL_VOICE));
    opus_encoder_ctl(encoder_, OPUS_SET_DTX(1));                 // enable DTX
    opus_encoder_ctl(encoder_, OPUS_SET_INBAND_FEC(1));          // enable FEC
    opus_encoder_ctl(encoder_, OPUS_SET_PACKET_LOSS_PERC(15));   // expected loss for FEC

    // Decoder: enable FEC
    opus_decoder_ctl(decoder_, OPUS_SET_GAIN(0));

    return true;
}

std::vector<uint8_t> OpusCodec::encode(const int16_t* pcm) {
    if (!encoder_ || !pcm) return {};

    // Max Opus packet for 20ms is well under 400 bytes
    std::vector<uint8_t> out(400);
    const int bytes = opus_encode(encoder_, pcm, kFrameSamples,
                                  out.data(), static_cast<opus_int32>(out.size()));
    if (bytes < 0) {
        return {};
    }

    out.resize(static_cast<size_t>(bytes));
    return out;
}

size_t OpusCodec::decode(std::span<const uint8_t> data, int16_t* out_pcm, bool fec) {
    if (!decoder_ || !out_pcm) return 0;

    const int samples = opus_decode(decoder_,
                                    data.empty() ? nullptr : data.data(),
                                    static_cast<opus_int32>(data.size()),
                                    out_pcm,
                                    kFrameSamples,
                                    fec ? 1 : 0);
    if (samples < 0) {
        return 0;
    }
    return static_cast<size_t>(samples);
}

size_t OpusCodec::decode_plc(int16_t* out_pcm) {
    // Packet Loss Concealment — pass nullptr
    return decode({}, out_pcm, false);
}

void OpusCodec::set_bitrate(int bitrate_bps) {
    if (!encoder_) return;
    bitrate_ = bitrate_bps;
    opus_encoder_ctl(encoder_, OPUS_SET_BITRATE(bitrate_));
}

} // namespace lighicall
