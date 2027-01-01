#pragma once

#include "devices/june-16th/June16thConfig.h"
#include "devices/june-16th/June16thParameters.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace analog::june_16th {

// The LFO of the default revision in one mode, for a loop over samples: a bent triangle, so its
// value is at(phase) of `rise` below `corner` and of `fall` from there to 1.
struct LfoRun {
    struct Curve {
        double c0, c1, c2;
        [[nodiscard]] double at(double phase) const noexcept {
            return c0 + phase * (c1 + phase * c2);
        }
    };
    double phase, increment, corner;
    Curve rise, fall;
};

// Spec P1: one phase for every mode; the shape is a function of the phase only.
class Lfo {
  public:
    void prepare(const June16thConfig &config, double sampleRate) noexcept;
    void reset() noexcept;

    // Keeps the phase. Off keeps the last rate and shape.
    void setMode(Mode mode) noexcept;

    // The value of line 1, -1 to +1 in I and II, at `fraction` (0 to 1) of this sample.
    [[nodiscard]] double valueAt(double fraction) const noexcept {
        const double phase = wrapped(phase_ + fraction * increments_[active_]);
        if (!isAverage_)
            return unitValueAt(phase);
        return (phase < riseShares_[active_] ? rises_ : falls_)[active_].at(phase);
    }

    void advance() noexcept; // to the next sample
    void advance(std::int64_t samples) noexcept;

    // The default revision only: run() to calculate with, takePhase() to go on from where it ended.
    [[nodiscard]] LfoRun run() const noexcept {
        return {phase_, increments_[active_], riseShares_[active_], rises_[active_],
                falls_[active_]};
    }
    void takePhase(double phase) noexcept { phase_ = phase; }

  private:
    [[nodiscard]] static double wrapped(double phase) noexcept {
        return phase >= 1.0 ? phase - 1.0 : phase;
    }
    [[nodiscard]] double unitValueAt(double phase) const noexcept; // v1 and v2

    // The triangle after R6 and C2 in its steady state, scaled to a fundamental of 1.
    struct FilteredTriangle {
        double cycleInTimeConstants = 0.0;
        double riseLag = 0.0, fallLag = 0.0;             // how far the output trails each ramp
        double riseTransient = 0.0, fallTransient = 0.0; // what is left of the last corner
        double scale = 0.0;

        [[nodiscard]] double at(double phase) const noexcept;
    };

    [[nodiscard]] static FilteredTriangle makeFilteredTriangle(double rateHz) noexcept;

    std::array<double, 3> increments_{}; // per sample, in I, II and I+II
    FilteredTriangle filteredTriangle_;
    bool isAverage_ = true;
    // Of the default revision, in I, II and I+II.
    std::array<double, 3> riseShares_{};
    std::array<LfoRun::Curve, 3> rises_{}, falls_{};
    std::optional<double> hold_;
    double startPhase_ = 0.0;
    double phase_ = 0.0;
    std::size_t active_ = 0; // index into increments_
};

} // namespace analog::june_16th
