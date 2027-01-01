#pragma once

#include <cmath>

// Not in the hardware: the balance of the dry sound and the chorus copy, and its smoothing.
namespace analog::june_16th {

// The copy gain at 100 % for v1 and v2. FITTED to the level of a secondary reference, not hardware
// validation.
inline constexpr double unitACopyScale = 1.220;

struct MixGains {
    double dry, copy;
};

// v1 and v2. 0 % gives exactly {1, 0}. The common factor grows with the first part of the knob, so
// the loudness of the sum stays near that of the input.
[[nodiscard]] inline MixGains mixGains(double percent, double copyScale) noexcept {
    const double part = percent / 100.0;
    const double rest = 1.0 - part;
    const double power = 1.0 + 0.75 * (1.0 - rest * rest * rest);
    return {rest * std::sqrt(power), copyScale * part * std::sqrt(power / 1.75)};
}

// The default revision: the same factor without the root, 0 % also exactly {1, 0}. FITTED to a
// secondary reference, not hardware validation.
[[nodiscard]] inline MixGains averageMixGains(double percent) noexcept {
    constexpr double copyScale = 1.2571; // at 100 %
    const double part = percent / 100.0;
    const double rest = 1.0 - part;
    const double factor = 1.0 + 0.75 * (1.0 - rest * rest * rest);
    return {rest * factor, copyScale * part * factor / 1.75};
}

// Two equal one-pole filters in series: no corner at the start, 99 % after 6.6 time constants,
// nothing to calculate at rest.
class SmoothedGain {
  public:
    void prepare(double sampleRate, double riseSeconds = 2.5e-3,
                 double fallSeconds = 2.5e-3) noexcept {
        riseStep_ = 1.0 - std::exp(-1.0 / (riseSeconds * sampleRate));
        fallStep_ = 1.0 - std::exp(-1.0 / (fallSeconds * sampleRate));
        step_ = riseStep_;
    }

    void setTarget(double target) noexcept {
        target_ = target;
        const double step = target < second_ ? fallStep_ : riseStep_;
        if (step == step_)
            return;
        // A new speed starts from the present value: what the first filter still holds from the
        // slow move would come out as a fast dip.
        step_ = step;
        first_ = second_;
    }
    void jumpToTarget() noexcept { first_ = second_ = target_; }

    [[nodiscard]] bool isAtTarget() const noexcept {
        return second_ == target_ && first_ == target_;
    }

    [[nodiscard]] bool isAtRest(double target) const noexcept {
        return target_ == target && isAtTarget();
    }

    [[nodiscard]] double next() noexcept {
        if (isAtTarget())
            return target_;
        first_ += step_ * (target_ - first_);
        second_ += step_ * (first_ - second_);
        if (std::abs(target_ - first_) < arrived && std::abs(target_ - second_) < arrived)
            jumpToTarget();
        return second_;
    }

  private:
    static constexpr double arrived = 1.0e-7;

    double riseStep_ = 1.0, fallStep_ = 1.0;
    double step_ = 1.0; // the one in use
    double target_ = 0.0;
    double first_ = 0.0, second_ = 0.0;
};

} // namespace analog::june_16th
