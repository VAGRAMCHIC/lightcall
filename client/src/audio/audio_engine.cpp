#include "audio_engine.h"

#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"

#include <cstring>
#include <iostream>

namespace lighicall {

AudioEngine::AudioEngine() {
    // ~200 ms of playback buffer (10 frames)
    playback_buffer_ = std::make_unique<RingBuffer>(OpusCodec::kFrameSamples * 12);
    capture_accum_.resize(OpusCodec::kFrameSamples);
}

AudioEngine::~AudioEngine() {
    stop();
}

bool AudioEngine::init(int bitrate_bps) {
    if (!codec_.init(bitrate_bps)) {
        std::cerr << "[AudioEngine] Opus init failed\n";
        return false;
    }

    ma_device_config capture_cfg = ma_device_config_init(ma_device_type_capture);
    capture_cfg.capture.format   = ma_format_s16;
    capture_cfg.capture.channels = OpusCodec::kChannels;
    capture_cfg.sampleRate       = OpusCodec::kSampleRate;
    capture_cfg.periodSizeInFrames = 240; // 5 ms @ 48k → low latency
    capture_cfg.periods          = 3;
    capture_cfg.dataCallback     = capture_callback;
    capture_cfg.pUserData        = this;

    ma_device_config playback_cfg = ma_device_config_init(ma_device_type_playback);
    playback_cfg.playback.format   = ma_format_s16;
    playback_cfg.playback.channels = OpusCodec::kChannels;
    playback_cfg.sampleRate        = OpusCodec::kSampleRate;
    playback_cfg.periodSizeInFrames = 240;
    playback_cfg.periods           = 3;
    playback_cfg.dataCallback      = playback_callback;
    playback_cfg.pUserData         = this;

    capture_device_ = new ma_device;
    if (ma_device_init(nullptr, &capture_cfg, capture_device_) != MA_SUCCESS) {
        std::cerr << "[AudioEngine] Failed to init capture device\n";
        delete capture_device_;
        capture_device_ = nullptr;
        return false;
    }

    playback_device_ = new ma_device;
    if (ma_device_init(nullptr, &playback_cfg, playback_device_) != MA_SUCCESS) {
        std::cerr << "[AudioEngine] Failed to init playback device\n";
        ma_device_uninit(capture_device_);
        delete capture_device_;
        capture_device_ = nullptr;
        delete playback_device_;
        playback_device_ = nullptr;
        return false;
    }

    return true;
}

bool AudioEngine::start() {
    if (running_.load()) return true;
    if (!capture_device_ || !playback_device_) return false;

    playback_buffer_->clear();
    capture_accum_pos_ = 0;
    was_speaking_ = false;

    if (ma_device_start(capture_device_) != MA_SUCCESS) {
        std::cerr << "[AudioEngine] Failed to start capture\n";
        return false;
    }
    if (ma_device_start(playback_device_) != MA_SUCCESS) {
        std::cerr << "[AudioEngine] Failed to start playback\n";
        ma_device_stop(capture_device_);
        return false;
    }

    running_.store(true);
    return true;
}

void AudioEngine::stop() {
    if (!running_.exchange(false)) return;

    if (capture_device_) {
        ma_device_stop(capture_device_);
        ma_device_uninit(capture_device_);
        delete capture_device_;
        capture_device_ = nullptr;
    }
    if (playback_device_) {
        ma_device_stop(playback_device_);
        ma_device_uninit(playback_device_);
        delete playback_device_;
        playback_device_ = nullptr;
    }
}

void AudioEngine::set_encoded_callback(EncodedCallback cb) {
    encoded_cb_ = std::move(cb);
}

void AudioEngine::set_bitrate(int bitrate_bps) {
    codec_.set_bitrate(bitrate_bps);
}

bool AudioEngine::push_remote_packet(const uint8_t* data, size_t len, uint16_t /*sequence*/, bool fec) {
    if (!running_.load(std::memory_order_relaxed)) return false;

    const size_t samples = codec_.decode({data, len}, decode_buf_, fec);
    if (samples == 0) return false;

    const size_t written = playback_buffer_->write(decode_buf_, samples);
    if (written < samples) {
        // buffer full — drop oldest? for now just count
        // (better jitter buffer will handle this later)
    }
    return true;
}

void AudioEngine::push_plc() {
    if (!running_.load(std::memory_order_relaxed)) return;

    const size_t samples = codec_.decode_plc(decode_buf_);
    if (samples > 0) {
        playback_buffer_->write(decode_buf_, samples);
    }
}

// -------------------- miniaudio callbacks --------------------

void AudioEngine::capture_callback(ma_device* device, void* /*output*/, const void* input, unsigned int frame_count) {
    auto* self = static_cast<AudioEngine*>(device->pUserData);
    if (self && input) {
        self->process_capture(static_cast<const int16_t*>(input), frame_count);
    }
}

void AudioEngine::playback_callback(ma_device* device, void* output, const void* /*input*/, unsigned int frame_count) {
    auto* self = static_cast<AudioEngine*>(device->pUserData);
    if (self && output) {
        self->process_playback(static_cast<int16_t*>(output), frame_count);
    }
}

void AudioEngine::process_capture(const int16_t* input, uint32_t frames) {
    size_t offset = 0;

    while (offset < frames) {
        const size_t need = OpusCodec::kFrameSamples - capture_accum_pos_;
        const size_t take = std::min(static_cast<size_t>(frames - offset), need);

        std::memcpy(capture_accum_.data() + capture_accum_pos_,
                    input + offset,
                    take * sizeof(int16_t));

        capture_accum_pos_ += take;
        offset += take;

        if (capture_accum_pos_ == OpusCodec::kFrameSamples) {
            // Full 20 ms frame → encode
            auto encoded = codec_.encode(capture_accum_.data());
            capture_accum_pos_ = 0;

            if (!encoded.empty() && encoded_cb_) {
                const uint16_t seq = next_sequence_.fetch_add(1, std::memory_order_relaxed);
                const uint8_t  ts  = next_timestamp_.fetch_add(1, std::memory_order_relaxed);

                // Simple VAD-like marker: if packet is very small → likely DTX
                const bool dtx = encoded.size() <= 2;
                const bool marker = !was_speaking_ && !dtx;
                was_speaking_ = !dtx;

                encoded_cb_(encoded.data(), encoded.size(), seq, ts, dtx, marker);
            }
        }
    }
}

void AudioEngine::process_playback(int16_t* output, uint32_t frames) {
    const size_t got = playback_buffer_->read(output, frames);
    if (got < frames) {
        // Underrun — fill the rest with silence
        std::memset(output + got, 0, (frames - got) * sizeof(int16_t));
        playback_underruns_.fetch_add(1, std::memory_order_relaxed);
    }
}

} // namespace lighicall
