#pragma once

#include <cstddef>

// Every part value and measured number of the model, spec section 4.
namespace analog::june_16th {

// Spec section 3 "Operating points": sample 1.0 at the input of the panel.
inline constexpr double fullScaleVolts = 6.0;

// Spec S1: the PNP and NPN followers as linear transistors.
inline constexpr double thermalVolts = 25.9e-3;
inline constexpr double followerCurrentGain = 200.0; // ASSUMED; the grades allow 120 to 400

// Spec S1 and S4: one emitter-follower low-pass section.
struct FollowerSection {
    double seriesOhms; // each of the two resistors
    double emitterOhms;
    double followerAmps;
};

inline constexpr FollowerSection preFirstSection{22.0e3, 22.0e3, 0.65e-3};
inline constexpr FollowerSection preSecondSection{22.0e3, 10.0e3, 1.37e-3};
inline constexpr FollowerSection postFirstSection{22.0e3, 10.0e3, 0.92e-3};
inline constexpr FollowerSection postSecondSection{22.0e3, 10.0e3, 0.85e-3};

// Spec S1, S2 and S4: the capacitors that set the bass and the treble. "Emitter" runs from the
// joint of the section's two resistors to its emitter, "base" from its base to ground.
struct FilterCapacitors {
    double pre1Emitter, pre1Base, pre2Emitter, pre2Base;
    double lineCoupling; // C6, one per line
    double lineShunt;    // C7
    double sumShunt;     // C10
    double post1Emitter, post1Base, post2Emitter, post2Base;
    double outputCoupling; // C12
};

inline constexpr FilterCapacitors drawingCapacitors{.pre1Emitter = 820e-12,
                                                    .pre1Base = 680e-12,
                                                    .pre2Emitter = 1800e-12,
                                                    .pre2Base = 270e-12,
                                                    .lineCoupling = 0.1e-6,
                                                    .lineShunt = 2200e-12,
                                                    .sumShunt = 2200e-12,
                                                    .post1Emitter = 820e-12,
                                                    .post1Base = 680e-12,
                                                    .post2Emitter = 1800e-12,
                                                    .post2Base = 270e-12,
                                                    .outputCoupling = 1.0e-6};
// FITTED to the tone of a secondary reference, not hardware validation and not real parts.
inline constexpr FilterCapacitors averageCapacitors{.pre1Emitter = 100e-12,
                                                    .pre1Base = 216.8e-12,
                                                    .pre2Emitter = 2512e-12,
                                                    .pre2Base = 28.91e-12,
                                                    .lineCoupling = 0.5e-6,
                                                    .lineShunt = 110.1e-12,
                                                    .sumShunt = 3049e-12,
                                                    .post1Emitter = 1106e-12,
                                                    .post1Base = 591.7e-12,
                                                    .post2Emitter = 2028e-12,
                                                    .post2Base = 33.75e-12,
                                                    .outputCoupling = 5.0e-6};
// The same for I+II: its faster clock loses less treble, so the filter behind the chip takes more.
inline constexpr FilterCapacitors averageFastCapacitors = [] {
    FilterCapacitors capacitors = averageCapacitors;
    capacitors.sumShunt = 3248e-12;
    capacitors.post1Emitter = 1179e-12;
    capacitors.post1Base = 583.7e-12;
    capacitors.post2Emitter = 1182e-12;
    capacitors.post2Base = 19.12e-12;
    return capacitors;
}();

// Spec S2: the input of one delay line. The filter drives two of them (spec S1).
inline constexpr double linesPerFilter = 2.0;
inline constexpr double lineSeriesOhms = 10.0e3;      // R15
inline constexpr double lineBiasBranchOhms = 104.0e3; // R14 and the trimmer behind it

// Spec S3.
inline constexpr std::size_t storedValues = 128; // the delay in clock periods; two values in each
inline constexpr double chipGainLoadOhms = 100.0e3; // the load that chipGainDb is defined into

// Spec S4.
// The chip's output resistance: with averageCapacitors, then FITTED per side to unit A, reason for
// the difference unknown.
inline constexpr double averageChipOutputOhms = 7000.0;
inline constexpr double unitAChipOutputOhmsLeft = 6500.0;
inline constexpr double unitAChipOutputOhmsRight = 7590.0;
inline constexpr double chipSeriesOhms = 3.3e3;   // R18 or R19
inline constexpr double sumShuntOhms = 47.0e3;    // R20
inline constexpr double outputShuntOhms = 22.0e3; // R27

// Spec S5.
inline constexpr double mixerDryOhms = 47.0e3; // R86
inline constexpr double mixerWetOhms = 39.0e3; // R89, also a load of S4

// Spec P1.
struct LfoRates {
    double oneHz, twoHz, oneAndTwoHz;
};
inline constexpr LfoRates ratesV1{0.5135, 0.8633, 9.749}; // measured, unit A
inline constexpr LfoRates ratesV2{0.41, 0.69, 8.1};       // calculated
inline constexpr double riseShare = 0.487;                // of the cycle, line 1; v1 and v2
inline constexpr double shapingOhms = 150.0e3;            // R6, I+II only
inline constexpr double shapingFarads = 1.0e-6;           // C2

// Spec P2, "chip only" rows.
struct DelayRange {
    double shortestSeconds, longestSeconds;
};
// The default revision. FITTED to a secondary reference, not hardware validation.
// All of its I+II: speed, shape and delay, the same on both sides.
struct FastMovement {
    double hz;
    double riseShare; // of the cycle, line 1
    double bend;      // of half the sweep, at the middle of line 1
    DelayRange chip;  // total delay less the 0.0712 ms lag of the filters
};
inline constexpr FastMovement averageFastMovement{9.750, 0.5, 0.25, {0.788657e-3, 1.48866e-3}};
inline constexpr FastMovement labFastMovement{9.749, 0.487, 0.0, {3.27881e-3, 3.67881e-3}};
// I and II.
inline constexpr LfoRates averageRates{0.5132, 0.8629, averageFastMovement.hz};
inline constexpr double averageRiseShare = 0.5;
inline constexpr double averageBend = 0.25;
inline constexpr DelayRange averageSlowSweep{1.61881e-3, 5.30881e-3};
// Unit A.
inline constexpr DelayRange slowSweepLeft{1.465e-3, 5.116e-3}; // I and II
inline constexpr DelayRange slowSweepRight{1.463e-3, 5.348e-3};
inline constexpr DelayRange fastSweepLeft{3.165e-3, 3.479e-3}; // I+II
inline constexpr DelayRange fastSweepRight{3.239e-3, 3.563e-3};
// The stored values plus the half period of the clock hold.
inline constexpr double periodsPerDelay = static_cast<double>(storedValues) + 0.5;
// Spec P1, "V2": factors on half the sweep.
inline constexpr double slowSweepFactorV2 = 1.18;
inline constexpr double fastSweepFactorV2 = 1.4;

// Spec P3.
inline constexpr double fadeSeconds = 15.0e-3;
inline constexpr double hardwareOffWaitSeconds = 45.0e-3; // the fade then ends at 60 ms
inline constexpr double hardwareOnWaitSeconds = 100.0e-3; // the fade then ends at 115 ms

} // namespace analog::june_16th
