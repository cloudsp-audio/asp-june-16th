#pragma once

#include "devices/june-16th/MixLaw.h"

#include <algorithm>
#include <cmath>
#include <optional>

namespace analog::june_16th {

// Not in the hardware: mutes the model's own noise while the input is quiet. It never touches the
// music. All values are design choices, not measured.
class NoiseGate {
  public:
    void prepare(double sampleRate) noexcept {
        gain_.prepare(sampleRate, attackSeconds / timeConstants, releaseSeconds / timeConstants);
        holdSamples_ = static_cast<int>(std::lround(holdSeconds * sampleRate));
    }

    void setEnabled(bool isEnabled) noexcept { isEnabled_ = isEnabled; }

    // Closed if enabled, otherwise a gain of 1.
    void reset() noexcept {
        isOpen_ = false;
        holdLeft_ = 0;
        setTargetGain();
        gain_.jumpToTarget();
    }

    // The gain for the noise. Give it every sample, also while disabled, so that it knows the input
    // when it is enabled.
    [[nodiscard]] double next(double inputPeak) noexcept {
        if (inputPeak > (isOpen_ ? stayOpenLevel : openLevel)) {
            isOpen_ = true;
            holdLeft_ = holdSamples_;
        } else if (holdLeft_ > 0) {
            --holdLeft_;
        } else {
            isOpen_ = false;
        }
        setTargetGain();
        return gain_.next();
    }

    // Runs over `count` samples at once if the gain is the same in all of them; otherwise it
    // changes nothing and gives no value. peakAt(i): the input peak of sample i.
    template <typename PeakAt>
    [[nodiscard]] std::optional<double> steadyGain(int count, PeakAt peakAt) noexcept {
        setTargetGain(); // the gate may have been switched on or off
        if (!gain_.isAtTarget())
            return {};
        if (isOpen_) {
            if (holdLeft_ < count)
                return {};
            int quiet = 0; // samples since the last one that keeps it open
            while (quiet < count && !(peakAt(count - 1 - quiet) > stayOpenLevel))
                ++quiet;
            holdLeft_ = quiet == count ? holdLeft_ - count : holdSamples_ - quiet;
            return gain_.next();
        }
        for (int i = 0; i < count; ++i)
            if (peakAt(i) > openLevel)
                return {};
        holdLeft_ = std::max(holdLeft_ - count, 0);
        return gain_.next();
    }

    // next(0.0) would change nothing.
    [[nodiscard]] bool isAtRest() const noexcept {
        return !isOpen_ && holdLeft_ == 0 && gain_.isAtRest(isEnabled_ ? 0.0 : 1.0);
    }
    // At rest: whether it mutes the noise.
    [[nodiscard]] bool isEnabled() const noexcept { return isEnabled_; }

  private:
    static constexpr double openLevel = 1.0e-3;                   // -60 dBFS
    static constexpr double stayOpenLevel = 5.011872336272722e-4; // -66 dBFS
    static constexpr double attackSeconds = 2.0e-3;               // to 99 %
    static constexpr double releaseSeconds = 30.0e-3;             // to 99 %
    static constexpr double timeConstants = 6.638;                // SmoothedGain to 99 %
    // Longer than a half wave at 20 Hz, or bass would make the gate chatter.
    static constexpr double holdSeconds = 30.0e-3;

    void setTargetGain() noexcept { gain_.setTarget(isOpen_ || !isEnabled_ ? 1.0 : 0.0); }

    SmoothedGain gain_;
    bool isEnabled_ = false;
    bool isOpen_ = false;
    int holdSamples_ = 0;
    int holdLeft_ = 0;
};

} // namespace analog::june_16th
