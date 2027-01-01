#pragma once

#include <cmath>
#include <cstdint>
#include <numbers>

namespace analog::june_16th {

// Not in the hardware: white noise in front of the chorus, the same on both sides. The level in the
// audible band does not depend on the sample rate.
class InputNoise {
  public:
    void prepare(double sampleRate) noexcept {
        // The noise spreads from 0 Hz to half the rate, so its RMS value grows with the rate.
        const double rms = rmsAt48kHz * std::sqrt(sampleRate / 48000.0);
        // Even spread over the range of the integers: its RMS value is the largest value / sqrt(3).
        scale_ = rms * std::numbers::sqrt3 / 9223372036854775808.0;
    }

    // Same sequence after every reset.
    void reset() noexcept { state_ = 0x6A09E667F3BCC908u; }

    // SplitMix64.
    [[nodiscard]] double next() noexcept {
        state_ += 0x9E3779B97F4A7C15u;
        std::uint64_t z = state_;
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9u;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBu;
        return scale_ * static_cast<double>(static_cast<std::int64_t>(z ^ (z >> 31)));
    }

    // As if next() had been called that often.
    void skip(int samples) noexcept {
        state_ += static_cast<std::uint64_t>(samples) * 0x9E3779B97F4A7C15u;
    }

  private:
    // Over the whole band. FITTED to a secondary reference, not hardware validation.
    static constexpr double rmsAt48kHz = 2.905e-4;

    double scale_ = 0.0;
    std::uint64_t state_ = 0;
};

} // namespace analog::june_16th
