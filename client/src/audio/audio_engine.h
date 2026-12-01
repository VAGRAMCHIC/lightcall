#pragma once

#include "ring_buffer.h"
#include "opus_codec.h"

#include <atomic>
#include <thread>
#include <functional>
#include <vector>
#include <cstdint>
#include <memory>

struct ma_device; // forward from miniaudio

namespace lighicall {

class AudioEngine {
public:
    // Callback: encoded Opus packet ready to send over network
    using EncodedCallback = std::function<void(const uint8_t* data, size_t len,
                                               uint16_t sequence, uint8_t timestamp,
                                               bool dtx, bool marker)>;

    AudioEngine();
    ~AudioEngine();

    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    // Initialize audio devices + Opus. Call once before start().
    bool init(int bitrate_bps = 32000);

    // Start capture + playback threads/callbacks
    bool start();
    void stop();

    bool is_running() const { return running_.load(std::memory_order_relaxed); }

    // Feed received Opus packet from network (jitter buffer lives outside for now)
    // Returns true if packet was accepted
    bool push_remote_packet(const uint8_t* data, size_t len, uint16_t sequence,
                            bool fec = false);

    // Generate PLC frame when packet is missing
    void push_plc();

    // Set callback that will be called from audio capture path when a frame is encoded
    void set_encoded_callback(EncodedCallback cb);

    // Stats (approximate)
    uint32_t capture_overruns()  const { return capture_overruns_.load(std::memory_order_relaxed); }
    uint32_t playback_underruns() const { return playback_underruns_.load(std::memory_order_relaxed); }

    void set_bitrate(int bitrate_bps);

private:
    // miniaudio: void (*)(ma_device*, void* output, const void* input, ma_uint32 frameCount)
    static void capture_callback(ma_device* device, void* output, const void* input, unsigned int frame_count);
    static void playback_callback(ma_device* device, void* output, const void* input, unsigned int frame_count);

    void process_capture(const int16_t* input, uint32_t frames);
    void process_playback(int16_t* output, uint32_t frames);

    // Devices (miniaudio)
    ma_device* capture_device_  = nullptr;
    ma_device* playback_device_ = nullptr;

    // Codec
    OpusCodec codec_;

    // Buffers
    // Capture: mic -> accumulate 20ms -> encode
    std::vector<int16_t> capture_accum_;
    size_t capture_accum_pos_ = 0;

    // Playback: decoded frames queue
    std::unique_ptr<RingBuffer> playback_buffer_;

    // Sequence / timestamp for outgoing packets
    std::atomic<uint16_t> next_sequence_{0};
    std::atomic<uint8_t>  next_timestamp_{0};
    bool was_speaking_ = false;

    EncodedCallback encoded_cb_;

    std::atomic<bool> running_{false};
    std::atomic<uint32_t> capture_overruns_{0};
    std::atomic<uint32_t> playback_underruns_{0};

    // Temporary decode buffer
    int16_t decode_buf_[OpusCodec::kFrameSamples]{};
};

} // namespace lighicall
