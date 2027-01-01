#include "devices/june-16th/WetLine.h"

#include "devices/june-16th/ChipLimit.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>

namespace analog::june_16th {

namespace {

// At 44.1 kHz up to 7.8 ticks fall in one sample on average.
constexpr int tickLimit = 12;

// The input correction, w[n] = b0 x[n] + b1 x[n - 1] - a1 w[n - 1], for every sample rate: within
// 0.001 dB up to 0.23 x rate. Gain 1 at 0 Hz.
constexpr double correctionA1 = 0.311275;
constexpr double correctionB1 = 0.020062;
constexpr double correctionB0 = 1.0 + correctionA1 - correctionB1;

// Spec P1: a change among the active modes glides, because a jump of the clock clicks.
constexpr double glideSeconds = 0.015;

// Below -240 dBFS.
bool isNegligible(double value) noexcept { return std::abs(value) < 1.0e-12; }

template <std::size_t size> bool isNegligible(const std::array<double, size> &values) noexcept {
    return std::all_of(values.begin(), values.end(), [](double x) { return isNegligible(x); });
}

} // namespace

double chipOutputOhms(const June16thConfig &config, Side side) noexcept {
    if (config.chipOutputOhms)
        return *config.chipOutputOhms;
    if (config.revision == Revision::average)
        return averageChipOutputOhms;
    return side == Side::left ? unitAChipOutputOhmsLeft : unitAChipOutputOhmsRight;
}

double chipGain(const June16thConfig &config, Side side) noexcept {
    return std::pow(10.0, config.chipGainDb / 20.0) *
           (chipGainLoadOhms + chipOutputOhms(config, side)) / chipGainLoadOhms;
}

void WetLine::ModeBank::prepare(const FilterModes &modes, int poleOrder,
                                double sampleRate) noexcept {
    realCount = static_cast<std::size_t>(modes.realCount);
    pairCount = static_cast<std::size_t>(modes.pairCount);
    for (std::size_t i = 0; i < realCount; ++i) {
        pole[i] = modes.realPole[i] / sampleRate;
        decay[i] = std::exp(pole[i]);
        gain[i] = modes.realResidue[i] / sampleRate / std::pow(pole[i], poleOrder);
    }
    const auto store = [this](ModeState &target, std::size_t i, std::complex<double> value) {
        target[re(i)] = value.real();
        target[im(i)] = value.imag();
    };
    for (std::size_t i = 0; i < pairCount; ++i) {
        const std::complex<double> perSample = modes.pairPole[i] / sampleRate;
        store(pole, i, perSample);
        store(decay, i, std::exp(perSample));
        store(gain, i, modes.pairResidue[i] / sampleRate / std::pow(perSample, poleOrder));
    }
}

void WetLine::ModeBank::advance(ModeState &state) const noexcept {
    for (std::size_t i = 0; i < realCount; ++i)
        state[i] *= decay[i];
    for (std::size_t i = 0; i < pairCount; ++i) {
        const double x = state[re(i)], y = state[im(i)];
        state[re(i)] = x * decay[re(i)] - y * decay[im(i)];
        state[im(i)] = x * decay[im(i)] + y * decay[re(i)];
    }
}

void WetLine::ModeBank::excite(ModeState &state, double amount) const noexcept {
    for (std::size_t i = 0; i < state.size(); ++i)
        state[i] += amount * gain[i];
}

void WetLine::ModeBank::exciteEarlier(ModeState &state, double amount, double age) const noexcept {
    for (std::size_t i = 0; i < realCount; ++i)
        state[i] += amount * gain[i] * std::exp(pole[i] * age);
    for (std::size_t i = 0; i < pairCount; ++i) {
        const double size = amount * std::exp(pole[re(i)] * age);
        const double x = size * std::cos(pole[im(i)] * age);
        const double y = size * std::sin(pole[im(i)] * age);
        state[re(i)] += x * gain[re(i)] - y * gain[im(i)];
        state[im(i)] += x * gain[im(i)] + y * gain[re(i)];
    }
}

double WetLine::ModeBank::output(const ModeState &state) const noexcept {
    double sum = 0.0;
    for (std::size_t i = 0; i < realCount; ++i)
        sum += state[i];
    for (std::size_t i = 0; i < pairCount; ++i)
        sum += 2.0 * state[re(i)];
    return sum;
}

double WetLine::ModeBank::outputLater(const ModeState &state, double time) const noexcept {
    double sum = 0.0;
    for (std::size_t i = 0; i < realCount; ++i)
        sum += state[i] * std::exp(pole[i] * time);
    for (std::size_t i = 0; i < pairCount; ++i) {
        const double angle = pole[im(i)] * time;
        sum += 2.0 * std::exp(pole[re(i)] * time) *
               (state[re(i)] * std::cos(angle) - state[im(i)] * std::sin(angle));
    }
    return sum;
}

void WetLine::prepare(const June16thConfig &config, Side side, const FilterModes &pre,
                      const FilterModes &post, double sampleRate) noexcept {
    pre_.prepare(pre, 2, sampleRate);
    post_.prepare(post, 1, sampleRate);
    preSlopeGain_ = -pre_.output(pre_.gain);
    chipGain_ = chipGain(config, side);
    for (const Mode mode : {Mode::off, Mode::one, Mode::two, Mode::oneAndTwo}) {
        const ClockLaw law = clockLaw(side, mode, config.revision, config.singleFastCopy);
        const double scale = sampleRate / periodsPerDelay;
        periodLaws_[static_cast<std::size_t>(mode)] = {law.middle * scale, law.half * scale};
    }
    glideLength_ = glideSeconds * sampleRate;
    reset();
}

void WetLine::reset() noexcept {
    preState_ = {};
    postState_ = {};
    previousInput_ = 0.0;
    previousCorrected_ = 0.0;
    slope_ = 0.0;
    stored_ = {};
    position_ = 0;
    filledCount_ = 0;
    previousRead_ = 0.0;
    held_ = 0.0;
    nextTick_ = 1.0;
    glideAge_ = glideLength_;
    glideStart_ = 0.0;
}

double WetLine::periodAt(double fraction, const Lfo &lfo, Mode mode) const noexcept {
    const PeriodLaw &law = periodLaws_[static_cast<std::size_t>(mode)];
    const double period = law.middle + law.half * lfo.valueAt(fraction);
    if (glideAge_ + fraction >= glideLength_)
        return period;
    return period + glideLeft(fraction);
}

// A raised cosine.
double WetLine::glideLeft(double fraction) const noexcept {
    const double age = glideAge_ + fraction;
    return glideStart_ * (0.5 + 0.5 * std::cos(std::numbers::pi * age / glideLength_));
}

double WetLine::periodNow(const Lfo &lfo, Mode mode) const noexcept {
    return periodAt(0.0, lfo, mode);
}

void WetLine::startGlide(double oldPeriod, const Lfo &lfo, Mode newMode) noexcept {
    glideAge_ = glideLength_; // so that periodNow() gives the new law alone
    glideStart_ = oldPeriod - periodNow(lfo, newMode);
    glideAge_ = 0.0;
}

double WetLine::processSample(double input, const Lfo &lfo, Mode mode) noexcept {
    const double corrected =
        correctionB0 * input + correctionB1 * previousInput_ - correctionA1 * previousCorrected_;
    const double slope = corrected - previousCorrected_;
    // Spec S1 + S2. The response to a straight line is preSlopeGain_ x slope plus decaying modes,
    // so only a change of slope excites them. DC does not pass (C6).
    pre_.advance(preState_);
    pre_.excite(preState_, slope - slope_);
    previousInput_ = input;
    previousCorrected_ = corrected;
    slope_ = slope;
    post_.advance(postState_);
    runClock(lfo, mode, [this] { tick(nextTick_); });
    if (glideAge_ < glideLength_)
        glideAge_ += 1.0;
    return post_.output(postState_);
}

template <typename Tick> void WetLine::runClock(const Lfo &lfo, Mode mode, Tick tick) noexcept {
    for (int count = 0; nextTick_ <= 1.0 && count < tickLimit; ++count) {
        tick();
        // The longer periods make up for the lead of the input correction.
        const double period =
            periodAt(nextTick_, lfo, mode) + inputCorrectionLead / periodsPerDelay;
        nextTick_ += period / static_cast<double>(ticksPerPeriod);
    }
    // Never negative, even if the limit was reached.
    nextTick_ = std::max(nextTick_ - 1.0, 0.0);
}

bool WetLine::isEmpty() const noexcept {
    return isFilled() && glideAge_ >= glideLength_ && isNegligible(previousInput_) &&
           isNegligible(previousCorrected_) && isNegligible(slope_) &&
           isNegligible(previousRead_) && isNegligible(held_) && isNegligible(preState_) &&
           isNegligible(postState_) && isNegligible(stored_);
}

void WetLine::clearRemains() noexcept {
    preState_ = {};
    postState_ = {};
    previousInput_ = previousCorrected_ = slope_ = 0.0;
    stored_ = {};
    previousRead_ = 0.0;
    held_ = 0.0;
}

// The place in the line does not matter while all its values are 0.
void WetLine::rest(const Lfo &lfo, Mode mode) noexcept {
    runClock(lfo, mode, [] {});
}

// Spec S3: one value in, the mean of the two from 128 clock periods before out. Spec S4 sees the
// output as a step.
void WetLine::tick(double fraction) noexcept {
    const double chipInput = preSlopeGain_ * slope_ + pre_.outputLater(preState_, fraction);
    const double read = stored_[position_];
    const double chipOutput = chipGain_ * 0.5 * (read + previousRead_);
    previousRead_ = read;
    stored_[position_] = limitChip(chipInput * fullScaleVolts) / fullScaleVolts;
    position_ = (position_ + 1) % lineLength;
    filledCount_ = std::min(filledCount_ + 1, lineLength);
    post_.exciteEarlier(postState_, chipOutput - held_, 1.0 - fraction);
    held_ = chipOutput;
}

} // namespace analog::june_16th
