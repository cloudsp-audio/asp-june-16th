#pragma once

#include <optional>

namespace analog::june_16th {

// average: movement, tone and copy level FITTED to a secondary reference, not hardware validation.
// v1: unit A's measured movement and tone, but not its distortion, noise or limiter; the Mix law is
// not unit A's either. v2: the early unit, calculated.
enum class Revision { average, v1, v2 };

// Spec section 3 "Code-level settings": fixed per instance, not plugin parameters.
struct June16thConfig {
    Revision revision = Revision::average;
    bool sumInputToMono = false; // feeds both lines with (L + R) / 2; each side keeps its own dry
    bool wetOnly = false;        // the copy alone, without the Mix gains; silence in Off
    double lfoStartPhase = 0.0;  // 0 to 1, set by reset()
    // -1 to +1; the straight LFO of line 1 stands still, line 2 follows by its sign rule
    std::optional<double> lfoHold;
    // 5600 to 9100, both sides; empty: the revision's own, spec S4
    std::optional<double> chipOutputOhms;
    double chipGainDb = 3.4;         // -4 to +4, into 100 kohm; FITTED, spec S3
    bool hardwareMuteTiming = false; // spec P3
    // Lab only, default revision: I+II with the movement labFastMovement.
    bool singleFastCopy = false;
};

[[nodiscard]] inline bool isValid(const June16thConfig &config) noexcept {
    // False for NaN too.
    const auto isWithin = [](double value, double minimum, double maximum) {
        return value >= minimum && value <= maximum;
    };
    return isWithin(config.lfoStartPhase, 0.0, 1.0) &&
           (!config.lfoHold || isWithin(*config.lfoHold, -1.0, 1.0)) &&
           (!config.chipOutputOhms || isWithin(*config.chipOutputOhms, 5600.0, 9100.0)) &&
           isWithin(config.chipGainDb, -4.0, 4.0);
}

} // namespace analog::june_16th
