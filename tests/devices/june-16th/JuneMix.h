#pragma once

// The Mix laws written out again on purpose, and a readout of both gains.
#include "devices/june-16th/ChorusMeter.h"

namespace june {

inline constexpr double kDefaultMix = 50.0;
// Level of the copy over the untouched input at mix 100 %, mean of 300 Hz to 1 kHz.
// First plugin, first-plugin-mix.csv.
inline constexpr double kFullCopyDb = 4.806;

struct MixPosition {
    double dry;
    double copy; // 1 at 100 %
};

inline double mixFactor(double m) { return 1.0 + 0.75 * (1.0 - (1.0 - m) * (1.0 - m) * (1.0 - m)); }

// The default revision: the first plugin's law, measured at 15 positions (step 13, round 4).
inline MixPosition mixAt(double percent) {
    const double m = percent / 100.0, p = mixFactor(m);
    return {(1.0 - m) * p, m * p / 1.75};
}

// Units A and V2, D-373 and D-374.
inline MixPosition unitMixAt(double percent) {
    const double m = percent / 100.0, g = mixFactor(m);
    return {(1.0 - m) * std::sqrt(g), m * std::sqrt(g / 1.75)};
}

struct MixFit {
    double dry, copy;
};

// Least squares of out = dry * in + copy * wet. `wet` is the same render with wetOnly.
inline MixFit fitMix(const Signal &in, const Signal &wet, const Signal &out, std::size_t from = 0) {
    const auto x = leastSquares<2>(out.size() - from, [&](std::size_t k) {
        const std::size_t n = from + k;
        return std::array<double, 3>{in[n], wet[n], out[n]};
    });
    return {x[0], x[1]};
}

// Largest sample that `fit` does not explain.
inline double leftOver(const MixFit &fit, const Signal &in, const Signal &wet, const Signal &out,
                       std::size_t from = 0) {
    double worst = 0.0;
    for (std::size_t n = from; n < out.size(); ++n) {
        const double error = std::abs(out[n] - fit.dry * in[n] - fit.copy * wet[n]);
        REQUIRE(std::isfinite(error));
        worst = std::max(worst, error);
    }
    return worst;
}

} // namespace june
