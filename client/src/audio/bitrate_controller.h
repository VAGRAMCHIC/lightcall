#pragma once

#include <algorithm>
#include <cstdint>

namespace lighicall {

// Simple loss/RTT-driven bitrate adaptation for Opus VoIP.
class BitrateController {
public:
    static constexpr int kMinBps = 16000;
    static constexpr int kMaxBps = 40000;
    static constexpr int kDefaultBps = 32000;
    static constexpr int kStepBps = 2000;

    explicit BitrateController(int start_bps = kDefaultBps)
        : bitrate_(std::clamp(start_bps, kMinBps, kMaxBps))
    {}

    int bitrate() const { return bitrate_; }

    // Feed remote receiver report (what the peer observes about OUR stream).
    // lost_delta: packets lost in last interval; expected_delta: packets that should have arrived.
    // rtt_ms: peer-reported or local RTT estimate.
    // Returns true if bitrate changed.
    bool on_report(uint16_t lost_delta, uint16_t expected_delta, uint16_t rtt_ms) {
        double loss = 0.0;
        if (expected_delta > 0) {
            loss = static_cast<double>(lost_delta) / static_cast<double>(expected_delta);
        }

        // EWMA
        if (!have_loss_) {
            loss_ewma_ = loss;
            have_loss_ = true;
        } else {
            loss_ewma_ = 0.7 * loss_ewma_ + 0.3 * loss;
        }
        rtt_ewma_ = (rtt_ewma_ == 0) ? rtt_ms : static_cast<uint16_t>(0.8 * rtt_ewma_ + 0.2 * rtt_ms);

        const int prev = bitrate_;

        // Aggressive drop on high loss
        if (loss_ewma_ > 0.15 || lost_delta >= 8) {
            bitrate_ = std::max(kMinBps, bitrate_ - 2 * kStepBps);
        } else if (loss_ewma_ > 0.05) {
            bitrate_ = std::max(kMinBps, bitrate_ - kStepBps);
        } else if (loss_ewma_ < 0.02 && rtt_ewma_ < 150) {
            // Good conditions — slowly ramp up
            good_streak_++;
            if (good_streak_ >= 3) {
                bitrate_ = std::min(kMaxBps, bitrate_ + kStepBps);
                good_streak_ = 0;
            }
        } else {
            good_streak_ = 0;
        }

        // High RTT: prefer stability at lower rate
        if (rtt_ewma_ > 300 && bitrate_ > 24000) {
            bitrate_ = std::max(24000, bitrate_ - kStepBps);
        }

        return bitrate_ != prev;
    }

    double loss_ewma() const { return loss_ewma_; }
    uint16_t rtt_ewma() const { return rtt_ewma_; }

private:
    int bitrate_;
    double loss_ewma_ = 0.0;
    bool have_loss_ = false;
    uint16_t rtt_ewma_ = 0;
    int good_streak_ = 0;
};

} // namespace lighicall
