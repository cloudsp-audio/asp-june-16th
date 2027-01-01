#include "devices/june-16th/Lfo.h"

#include "devices/june-16th/CircuitValues.h"
#include "devices/june-16th/DelayLaw.h"

#include <cmath>
#include <numbers>

namespace analog::june_16th {

namespace {

constexpr std::size_t fastIndex = 2; // I+II

[[nodiscard]] double triangleAt(double phase, double rise) noexcept {
    return phase < rise ? -1.0 + 2.0 * phase / rise : 1.0 - 2.0 * (phase - rise) / (1.0 - rise);
}

[[nodiscard]] const LfoRates &ratesOf(Revision revision) noexcept {
    if (revision == Revision::average)
        return averageRates;
    return revision == Revision::v2 ? ratesV2 : ratesV1;
}

// The triangle start + slope x phase, bent; the bend leaves the ends at -1 and +1.
[[nodiscard]] LfoRun::Curve bentLine(double start, double slope, double bend) noexcept {
    return {start + bend * (1.0 - start * start), slope - 2.0 * bend * start * slope,
            -bend * slope * slope};
}

} // namespace

void Lfo::prepare(const June16thConfig &config, double sampleRate) noexcept {
    const LfoRates &rates = ratesOf(config.revision);
    increments_ = {rates.oneHz / sampleRate, rates.twoHz / sampleRate,
                   rates.oneAndTwoHz / sampleRate};
    filteredTriangle_ = makeFilteredTriangle(rates.oneAndTwoHz);
    isAverage_ = config.revision == Revision::average;
    const FastMovement &fast = fastMovement(config.singleFastCopy);
    if (isAverage_)
        increments_[fastIndex] = fast.hz / sampleRate;
    riseShares_ = {averageRiseShare, averageRiseShare, fast.riseShare};
    hold_ = config.lfoHold;
    const std::array<double, 3> bends = {averageBend, averageBend, fast.bend};
    for (std::size_t i = 0; i < riseShares_.size(); ++i) {
        const double fallSlope = 2.0 / (1.0 - riseShares_[i]);
        rises_[i] = hold_ ? bentLine(*hold_, 0.0, bends[i])
                          : bentLine(-1.0, 2.0 / riseShares_[i], bends[i]);
        falls_[i] =
            hold_ ? rises_[i] : bentLine(1.0 + riseShares_[i] * fallSlope, -fallSlope, bends[i]);
    }
    startPhase_ = wrapped(config.lfoStartPhase);
    reset();
}

void Lfo::reset() noexcept { phase_ = startPhase_; }

void Lfo::setMode(Mode mode) noexcept {
    if (mode != Mode::off)
        active_ = static_cast<std::size_t>(mode) - 1;
}

double Lfo::unitValueAt(double phase) const noexcept {
    if (hold_)
        return *hold_;
    return active_ == fastIndex ? filteredTriangle_.at(phase) : triangleAt(phase, riseShare);
}

void Lfo::advance() noexcept { phase_ = wrapped(phase_ + increments_[active_]); }

void Lfo::advance(std::int64_t samples) noexcept {
    if (samples > 0)
        phase_ = std::fmod(phase_ + static_cast<double>(samples) * increments_[active_], 1.0);
}

// Spec P1, I+II. Times are in units of the time constant of R6 and C2.
Lfo::FilteredTriangle Lfo::makeFilteredTriangle(double rateHz) noexcept {
    const double cycle = 1.0 / (rateHz * shapingOhms * shapingFarads);
    const double riseTime = riseShare * cycle;
    const double fallTime = (1.0 - riseShare) * cycle;
    const double riseLag = 2.0 / riseTime;
    const double fallLag = -2.0 / fallTime;
    const double riseDecay = std::exp(-riseTime);
    const double fallDecay = std::exp(-fallTime);

    // Each corner value follows from the other one: a linear pair.
    const double upperOffset = 1.0 - riseLag + (1.0 + riseLag) * riseDecay;
    const double lowerOffset = -1.0 - fallLag + (fallLag - 1.0) * fallDecay;
    const double lower = (lowerOffset + upperOffset * fallDecay) / (1.0 - riseDecay * fallDecay);
    const double upper = upperOffset + lower * riseDecay;

    // The measured sweep is a sine fit, so the fundamental becomes 1, not the peak.
    constexpr double pi = std::numbers::pi;
    const double filterLoss = std::hypot(1.0, 2.0 * pi / cycle);
    const double triangleFundamental =
        2.0 * std::sin(pi * riseShare) / (pi * pi * riseShare * (1.0 - riseShare));

    return {.cycleInTimeConstants = cycle,
            .riseLag = riseLag,
            .fallLag = fallLag,
            .riseTransient = lower + 1.0 + riseLag,
            .fallTransient = upper - 1.0 + fallLag,
            .scale = filterLoss / triangleFundamental};
}

double Lfo::FilteredTriangle::at(double phase) const noexcept {
    const bool isRising = phase < riseShare;
    const double time = (isRising ? phase : phase - riseShare) * cycleInTimeConstants;
    const double lag = isRising ? riseLag : fallLag;
    const double transient = isRising ? riseTransient : fallTransient;
    return scale * (triangleAt(phase, riseShare) - lag + transient * std::exp(-time));
}

} // namespace analog::june_16th
