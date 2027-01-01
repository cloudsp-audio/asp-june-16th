#pragma once

#include "devices/june-16th/CircuitValues.h"
#include "devices/june-16th/June16thConfig.h"
#include "devices/june-16th/June16thParameters.h"

namespace analog::june_16th {

enum class Side { left, right };

[[nodiscard]] inline const FastMovement &fastMovement(bool singleFastCopy) noexcept {
    return singleFastCopy ? labFastMovement : averageFastMovement;
}

// Off counts as I. singleFastCopy: see June16thConfig, default revision only.
[[nodiscard]] inline const DelayRange &delayRange(Side side, Mode mode, Revision revision,
                                                  bool singleFastCopy = false) noexcept {
    const bool isFast = mode == Mode::oneAndTwo;
    if (revision == Revision::average)
        return isFast ? fastMovement(singleFastCopy).chip : averageSlowSweep;
    if (side == Side::left)
        return isFast ? fastSweepLeft : slowSweepLeft;
    return isFast ? fastSweepRight : slowSweepRight;
}

// Spec P2: the chip's clock period, a straight line against the LFO of line 1.
struct ClockLaw {
    double middle = 0.0, half = 0.0; // seconds of delay; half is negative on an inverted line

    [[nodiscard]] double periodSeconds(double lineOneLfo) const noexcept {
        return (middle + half * lineOneLfo) / periodsPerDelay;
    }
};

[[nodiscard]] inline ClockLaw clockLaw(Side side, Mode mode, Revision revision,
                                       bool singleFastCopy = false) noexcept {
    const bool isFast = mode == Mode::oneAndTwo;
    // Spec P1: line 2 is inverted in I and II, in phase in I+II. The average inverts it always.
    const bool isInverted = side == Side::right && !(isFast && revision != Revision::average);
    const double stretch =
        revision == Revision::v2 ? (isFast ? fastSweepFactorV2 : slowSweepFactorV2) : 1.0;

    const DelayRange &range = delayRange(side, mode, revision, singleFastCopy);
    const double middle = 0.5 * (range.longestSeconds + range.shortestSeconds);
    const double half = 0.5 * (range.longestSeconds - range.shortestSeconds) * stretch;
    return {middle, isInverted ? -half : half};
}

[[nodiscard]] inline double chipPeriodSeconds(Side side, Mode mode, Revision revision,
                                              double lineOneLfo,
                                              bool singleFastCopy = false) noexcept {
    return clockLaw(side, mode, revision, singleFastCopy).periodSeconds(lineOneLfo);
}

} // namespace analog::june_16th
