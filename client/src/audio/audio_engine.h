#pragma once

#include "ring_buffer.h"
#include "opus_codec.h"
#include "jitter_buffer.h"

#include <atomic>
#include <functional>
#include <vector>
#include <cstdint>
#include <memory>

struct ma_device;

namespace lighicall {

class AudioEngine {
public:
    using EncodedCallback = std::function<void(const uint8_t* data, size_t len,
                                               uint16_t sequence, uint8_t timestamp,
                                               bool dtx, bool marker)>;

    AudioEngine();
    ~AudioEngine();

    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    bool init(int bitrate_bps = 32000);
    bool start();
    void stop();

    bool is_running() const { return running_.load(std::memory_order_relaxed); }

    // Incoming network packet (encoded Opus) → jitter buffer
    bool push_remote_packet(const uint8_t* data, size_t len, uint16_t sequence,
                            bool fec = false);

    void set_encoded_callback(EncodedCallback cb);
    void set_bitrate(int bitrate_bps);

    uint32_t capture_overruns()   const { return capture_overruns_.load(std::memory_order_relaxed); }
    uint32_t playback_underruns() const { return playback_underruns_.load(std::memory_order_relaxed); }

    int  jitter_size_ms() const { return jitter_.size_ms(); }
    uint32_t jitter_plc() const { return jitter_.plc_frames(); }

private:
    static void capture_callback(ma_device* device, void* output, const void* input, unsigned int frame_count);
    static void playback_callback(ma_device* device, void* output, const void* input, unsigned int frame_count);

    void process_capture(const int16_t* input, uint32_t frames);
    void process_playback(int16_t* output, uint32_t frames);
    void fill_playback_from_jitter();

    ma_device* capture_device_  = nullptr;
    ma_device* playback_device_ = nullptr;

    OpusCodec codec_;
    JitterBuffer jitter_{60, 200}; // target 60ms, max 200ms

    std::vector<int16_t> capture_accum_;
    size_t capture_accum_pos_ = 0;

    std::unique_ptr<RingBuffer> playback_buffer_;

    std::atomic<uint16_t> next_sequence_{0};
    std::atomic<uint8_t>  next_timestamp_{0};
    bool was_speaking_ = false;

    EncodedCallback encoded_cb_;

    std::atomic<bool> running_{false};
    std::atomic<uint32_t> capture_overruns_{0};
    std::atomic<uint32_t> playback_underruns_{0};

    int16_t decode_buf_[OpusCodec::kFrameSamples]{};
};

} // namespace lighicall
