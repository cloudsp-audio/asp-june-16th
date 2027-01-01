// Spec sections 3 (controls) and 4 (S5, P3 and the order of the stages).
#include "devices/june-16th/June16th.h"

#include "components/math/FloatQuad.h"
#include "components/realtime/ScopedDenormalFlush.h"
#include "devices/june-16th/CircuitValues.h"
#include "devices/june-16th/DelayLaw.h"
#include "devices/june-16th/FilterModes.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <limits>
#include <numbers>
#include <optional>
#include <stdexcept>

namespace analog::june_16th {

namespace {

// Spec S5. The fixed gain and the inversion of the mixer are left out (spec section 3).
constexpr double wetGain = mixerDryOhms / mixerWetOhms;

// Then the copy is far below -240 dBFS. Counted in samples: the cut must not depend on the blocks.
constexpr double restSeconds = 2.5;

constexpr double tailInputPeak = 3.981071705534973; // +12 dBFS
constexpr double tailResidue = 1.0e-6;              // -120 dBFS
// Width 100 % gives 1.5 L - 0.5 R.
constexpr double widestPeakGain = 2.0;

// std::isfinite is a function call in MSVC.
bool isFinite(float sample) noexcept {
    return std::abs(sample) <= std::numeric_limits<float>::max();
}

float finiteOrZero(float sample) noexcept { return isFinite(sample) ? sample : 0.0f; }

const FilterCapacitors &capacitorsOf(Revision revision) noexcept {
    return revision == Revision::average ? averageCapacitors : drawingCapacitors;
}

MixGains mixGainsOf(Revision revision, double percent) noexcept {
    return revision == Revision::average ? averageMixGains(percent)
                                         : mixGains(percent, unitACopyScale);
}

// After its input has stopped, a filter's output is at most
// input peak x peakGain x exp(-slowestRate x seconds).
struct DecayBound {
    double peakGain = 0.0;
    double slowestRate = std::numeric_limits<double>::infinity(); // 1/s
};

DecayBound decayBoundOf(const FilterModes &modes) noexcept {
    DecayBound bound;
    for (std::size_t i = 0; i < static_cast<std::size_t>(modes.realCount); ++i) {
        bound.peakGain += std::abs(modes.realResidue[i] / modes.realPole[i]);
        bound.slowestRate = std::min(bound.slowestRate, -modes.realPole[i]);
    }
    for (std::size_t i = 0; i < static_cast<std::size_t>(modes.pairCount); ++i) {
        const double rate = -modes.pairPole[i].real();
        bound.peakGain += 2.0 * std::abs(modes.pairResidue[i]) / rate;
        bound.slowestRate = std::min(bound.slowestRate, rate);
    }
    return bound;
}

// A value waits at most half a period for its tick, 128 periods in the line, and is then part of
// the output for one more.
double longestDelaySeconds(Revision revision) noexcept {
    const double period = std::max(chipPeriodSeconds(Side::left, Mode::one, revision, 1.0),
                                   chipPeriodSeconds(Side::right, Mode::one, revision, -1.0));
    return (static_cast<double>(storedValues) + 1.5) * period;
}

// Upper bound for one side, not an estimate. The filters are in series: first the pre-filter falls
// to half the residue, then the line runs empty, then the post-filter loses what it held before.
double tailSeconds(const June16thConfig &config, Side side, const FilterModes &pre,
                   const FilterModes &post) noexcept {
    const DecayBound preBound = decayBoundOf(pre);
    const DecayBound postBound = decayBoundOf(post);
    // The chip's limit curve never returns more than its input. Mix gives the copy its largest gain
    // at 100 %.
    const double wetPeak = tailInputPeak * inputCorrectionPeakGain * preBound.peakGain *
                           chipGain(config, side) * postBound.peakGain * wetGain *
                           mixGainsOf(config.revision, 100.0).copy * widestPeakGain;
    const double nepers = std::log(wetPeak / (0.5 * tailResidue));
    return longestDelaySeconds(config.revision) + nepers / preBound.slowestRate +
           nepers / postBound.slowestRate;
}

} // namespace

June16th::June16th(const June16thConfig &config) : config_(config) {
    if (!isValid(config))
        throw std::invalid_argument("June16th: configuration out of range");
    for (std::size_t i = 0; i < parameterCount; ++i)
        targets_[i].store(parameterInfo[i].defaultValue);
}

void June16th::prepare(double sampleRate, int maxBlockSize, int numChannels) {
    const auto pre = solvePreFilter(capacitorsOf(config_.revision));
    maxBlockSize_ = std::max(maxBlockSize, 0);
    numChannels_ =
        static_cast<std::size_t>(std::clamp(numChannels, 0, static_cast<int>(maxChannels)));

    const auto samplesOf = [sampleRate](double seconds) {
        return static_cast<int>(std::lround(seconds * sampleRate));
    };
    fadeLength_ = std::max(1, samplesOf(fadeSeconds));
    offWait_ = config_.hardwareMuteTiming ? samplesOf(hardwareOffWaitSeconds) : 0;
    onWait_ = config_.hardwareMuteTiming ? samplesOf(hardwareOnWaitSeconds) : 0;

    lfo_.prepare(config_, sampleRate);
    dryGain_.prepare(sampleRate);
    copyGain_.prepare(sampleRate);
    noiseGain_.prepare(sampleRate);
    monoShare_.prepare(sampleRate);
    sideGain_.prepare(sampleRate);
    noise_.prepare(sampleRate);
    noiseGate_.prepare(sampleRate);
    tailSamples_ = 0;
    isSampled_ = config_.revision == Revision::average;
    if (isSampled_)
        copy_.prepare(config_, sampleRate);
    restSamples_ = samplesOf(restSeconds);
    for (const Side side : {Side::left, Side::right}) {
        const auto post =
            solvePostFilter(capacitorsOf(config_.revision), chipOutputOhms(config_, side));
        if (!pre || !post)
            throw std::runtime_error("June16th: a filter has no stable solution");
        if (!isSampled_)
            lines_[static_cast<std::size_t>(side)].prepare(config_, side, *pre, *post, sampleRate);
        // One more for the time fix of the input correction.
        const double seconds = tailSeconds(config_, side, *pre, *post);
        const double tail = std::ceil(seconds * sampleRate) + 1.0;
        tailSamples_ = std::max(tailSamples_, static_cast<int>(tail));
    }
    reset();
}

// stageResetCount_ counts over the instance's life and is not cleared.
void June16th::reset() noexcept {
    copy_.setOversampling(oversamplingFactor_.load(std::memory_order_relaxed));
    const Mode mode = requestedMode();
    isOn_ = mode != Mode::off;
    isRunning_ = isOn_;
    activeMode_ = isOn_ ? mode : Mode::one;
    fadePosition_ = isOn_ ? fadeLength_ : 0;
    waitSamples_ = 0;
    lfo_.reset();
    idleSamples_ = 0;
    noise_.reset();
    lfo_.setMode(activeMode_);
    resetLines();
    applyMixAndNoise();
    jumpToTargetGains();
}

void June16th::resetLines() noexcept {
    if (isSampled_) {
        silentSamples_ = restSamples_;
        return copy_.reset();
    }
    for (WetLine &line : lines_)
        line.reset();
}

bool June16th::setParameter(std::string_view id, double value) noexcept {
    if (std::isnan(value))
        return false;
    for (std::size_t i = 0; i < parameterCount; ++i) {
        const ParameterInfo &info = parameterInfo[i];
        if (info.id != id)
            continue;
        const double clamped = std::clamp(value, info.minimum, info.maximum);
        targets_[i].store(i == mix || i == width ? clamped : std::round(clamped));
        return true;
    }
    return false;
}

void June16th::setOversamplingFactor(int factor) noexcept {
    const unsigned int wanted = static_cast<unsigned int>(std::clamp(factor, 1, 16));
    oversamplingFactor_.store(static_cast<int>(std::bit_floor(wanted)));
}

Mode June16th::requestedMode() const noexcept {
    return static_cast<Mode>(static_cast<int>(targets_[chorusMode].load()));
}

void June16th::applyMixAndNoise() noexcept {
    const MixGains gains = mixGainsOf(config_.revision, targets_[mix].load());
    dryGain_.setTarget(gains.dry);
    copyGain_.setTarget(gains.copy);
    // Without noise the gate does not run; it learns the input again when the noise comes on.
    if (isSampled_ && noiseGain_.isAtRest(0.0))
        noiseGate_.reset();
    noiseGain_.setTarget(targets_[noise].load());
    monoShare_.setTarget(targets_[monoInput].load());
    sideGain_.setTarget(targets_[width].load() / parameterInfo[width].defaultValue);
    noiseGate_.setEnabled(targets_[noiseGate].load() != 0.0);
    if (!isRunning_)
        jumpToTargetGains();
}

void June16th::jumpToTargetGains() noexcept {
    dryGain_.jumpToTarget();
    copyGain_.jumpToTarget();
    noiseGain_.jumpToTarget();
    monoShare_.jumpToTarget();
    sideGain_.jumpToTarget();
    noiseGate_.reset();
}

// Spec P3. Between the active modes nothing fades: the clocks glide to the new law. A change during
// a fade turns it round at once.
void June16th::applyMode(Mode mode) noexcept {
    const bool wasOn = isOn_;
    isOn_ = mode != Mode::off;
    if (isOn_) {
        lfo_.advance(idleSamples_);
        idleSamples_ = 0;
        if (mode != activeMode_)
            changeActiveMode(mode);
        isRunning_ = true;
    }
    if (isOn_ == wasOn)
        return;
    waitSamples_ = 0;
    if (isOn_ && fadePosition_ == 0)
        waitSamples_ = onWait_;
    else if (!isOn_ && fadePosition_ == fadeLength_)
        waitSamples_ = offWait_;
}

void June16th::changeActiveMode(Mode mode) noexcept {
    if (isSampled_) {
        if (isRunning_)
            copy_.startGlide(lfo_, activeMode_, mode);
        activeMode_ = mode;
        return lfo_.setMode(mode);
    }
    std::array<double, maxChannels> oldPeriods{};
    for (std::size_t c = 0; c < maxChannels; ++c)
        oldPeriods[c] = lines_[c].periodNow(lfo_, activeMode_);
    activeMode_ = mode;
    lfo_.setMode(mode);
    // Stopped lines are empty: they start with the new law.
    if (isRunning_)
        for (std::size_t c = 0; c < maxChannels; ++c)
            lines_[c].startGlide(oldPeriods[c], lfo_, mode);
}

// A raised cosine: no corner at either end, so no click.
double June16th::fadeGain() const noexcept {
    if (fadePosition_ == fadeLength_)
        return 1.0;
    return 0.5 - 0.5 * std::cos(std::numbers::pi * fadePosition_ / fadeLength_);
}

bool June16th::isFilled(std::size_t channels) const noexcept {
    return std::all_of(lines_.begin(), lines_.begin() + static_cast<std::ptrdiff_t>(channels),
                       [](const WetLine &line) { return line.isFilled(); });
}

void June16th::advanceFade(bool isFilled) noexcept {
    if (waitSamples_ > 0) {
        --waitSamples_;
    } else if (isOn_) {
        // From Off the lines start empty: the sound would jump in when they fill.
        if (fadePosition_ < fadeLength_ && (fadePosition_ > 0 || isFilled))
            ++fadePosition_;
    } else if (fadePosition_ > 0) {
        --fadePosition_;
    }
    if (!isOn_ && fadePosition_ == 0) {
        isRunning_ = false;
        // processSampled() first computes the samples before this one.
        if (!isSampled_)
            resetLines();
    }
}

void June16th::process(float *const *io, int numChannels, int numSamples) noexcept {
    const analog::realtime::ScopedDenormalFlush denormalGuard;
    const std::size_t channels =
        std::min(static_cast<std::size_t>(std::max(numChannels, 0)), numChannels_);
    const int samples = std::min(numSamples, maxBlockSize_);
    if (io == nullptr || channels == 0 || samples <= 0)
        return;
    copy_.setOversampling(oversamplingFactor_.load(std::memory_order_relaxed));
    // Before the mode: while the lines are stopped the gains jump.
    applyMixAndNoise();
    applyMode(requestedMode());

    int index = 0;
    // Settings change between blocks only, so what is steady here stays so to the end of the block.
    const bool steady = isSteady();
    if (steady && canRest(io, channels, samples)) {
        rest(io, channels, samples);
        return;
    }
    if (isSampled_)
        return passThrough(io, channels, processSampled(io, channels, samples, steady), samples);
    Gains gains = steady ? nextGains() : Gains{};
    for (; index < samples && isRunning_; ++index) {
        if (!steady) {
            advanceFade(isFilled(channels));
            if (!isRunning_)
                break;
            gains = nextGains();
        }
        Frame dry{};
        for (std::size_t c = 0; c < channels; ++c)
            dry[c] = io[c] != nullptr ? finiteOrZero(io[c][index]) : 0.0f;
        const Frame out = processFrame(dry, channels, gains);
        for (std::size_t c = 0; c < channels; ++c)
            if (io[c] != nullptr)
                io[c][index] = static_cast<float>(out[c]);
    }
    passThrough(io, channels, index, samples);
}

// The mean of both sides, as in a secondary reference. Off keeps the stereo input, so the share
// follows the fade.
void June16th::blendToMono(Frame &frame, double share) noexcept {
    const double mean = 0.5 * (frame[0] + frame[1]);
    for (double &sample : frame)
        sample = share == 1.0 ? mean : sample + share * (mean - sample);
}

// Mid/side: the mono sum never changes.
void June16th::scaleSide(Frame &frame, double gain) noexcept {
    const double mid = 0.5 * (frame[0] + frame[1]);
    const double side = 0.5 * gain * (frame[0] - frame[1]);
    frame = {mid + side, mid - side};
}

// Dry sound and copy both carry the noise. Without it the frame stays untouched.
void June16th::addNoise(Frame &frame, double fade) noexcept {
    const double gateGain = noiseGate_.next(std::max(std::abs(frame[0]), std::abs(frame[1])));
    const double gain = noiseGain_.next();
    if (gain == 0.0)
        return;
    const double value = fade * gain * gateGain * noise_.next();
    for (double &sample : frame)
        sample += value;
}

// Fully on, and neither the fade nor the gains of Mix, mono input and width move.
bool June16th::isSteady() const noexcept {
    return isOn_ && fadePosition_ == fadeLength_ && waitSamples_ == 0 && dryGain_.isAtTarget() &&
           copyGain_.isAtTarget() && monoShare_.isAtTarget() && sideGain_.isAtTarget();
}

// While steady: the lines are empty and the block brings nothing new.
bool June16th::canRest(const float *const *io, std::size_t channels, int samples) const noexcept {
    const bool isNoiseSilent = noiseGain_.isAtRest(0.0) || noiseGate_.isEnabled();
    if (!isNoiseSilent || !noiseGain_.isAtTarget() || !noiseGate_.isAtRest())
        return false;
    for (std::size_t c = 0; c < channels; ++c)
        if ((io[c] != nullptr &&
             !std::all_of(io[c], io[c] + samples, [](float x) { return x == 0.0f; })) ||
            (!isSampled_ && !lines_[c].isEmpty()))
            return false;
    return !isSampled_ || silentSamples_ >= restSamples_;
}

// What must run on, so that the next sound comes out as without the rest. The zeros are written
// because the flush mode makes a subnormal input compare equal to 0.
void June16th::rest(float *const *io, std::size_t channels, int samples) noexcept {
    for (std::size_t c = 0; c < channels; ++c)
        if (io[c] != nullptr)
            std::fill(io[c], io[c] + samples, 0.0f);
    if (!noiseGain_.isAtRest(0.0))
        noise_.skip(samples);
    if (isSampled_)
        return copy_.rest(samples, lfo_, activeMode_);
    for (std::size_t c = 0; c < channels; ++c)
        lines_[c].clearRemains();
    for (int i = 0; i < samples; ++i) {
        for (std::size_t c = 0; c < channels; ++c)
            lines_[c].rest(lfo_, activeMode_);
        lfo_.advance();
    }
}

namespace {

using math::FloatQuad;
using math::loadQuad;
using math::quadOf;
using math::storeQuad;
using PartOfSide = std::array<float, StereoPart::longest>;

// The loops over a part run in whole groups of four; what lies past count is never used.

// A missing channel reads as silence, a sample that is not finite as 0.
void readSamples(const float *from, PartOfSide &to, std::size_t count) noexcept {
    if (from == nullptr) {
        to.fill(0.0f);
        return;
    }
    std::copy_n(from, count, to.data());
    std::fill_n(to.data() + count, (4 - count % 4) % 4, 0.0f);
    // 0 x a sample is 0, but not for one that is not finite.
    FloatQuad check = quadOf(0.0f);
    for (std::size_t i = 0; i < count; i += 4)
        check = check + quadOf(0.0f) * loadQuad(&to[i]);
    if (!math::isAllZero(check))
        for (std::size_t i = 0; i < count; ++i)
            to[i] = finiteOrZero(to[i]);
}

// share 0: no change; share 1: the mean of both sides.
void blendPart(StereoPart &part, FloatQuad share, std::size_t i) noexcept {
    const FloatQuad left = loadQuad(&part.left[i]), right = loadQuad(&part.right[i]);
    const FloatQuad mean = quadOf(0.5f) * left + quadOf(0.5f) * right, whole = quadOf(1.0f);
    storeQuad(math::chosen(share, whole, mean, left + share * (mean - left)), &part.left[i]);
    storeQuad(math::chosen(share, whole, mean, right + share * (mean - right)), &part.right[i]);
}

void setToMono(const StereoPart &part, StereoPart &mono, std::size_t count) noexcept {
    for (std::size_t i = 0; i < count; i += 4) {
        const FloatQuad mean =
            quadOf(0.5f) * loadQuad(&part.left[i]) + quadOf(0.5f) * loadQuad(&part.right[i]);
        storeQuad(mean, &mono.left[i]);
        storeQuad(mean, &mono.right[i]);
    }
}

// Spec S5 and the width (mid/side: the mono sum never changes). The dry sound is written as a
// change of the input, so that mix 0 % gives the input itself.
void mixPart(const StereoPart &dry, FloatQuad dryChange, FloatQuad copyGain, FloatQuad sideGain,
             const StereoPart &copy, std::size_t i, float *leftOut, float *rightOut) noexcept {
    const auto mixed = [&](const PartOfSide &direct, const PartOfSide &wet) {
        const FloatQuad x = loadQuad(&direct[i]);
        return (x + dryChange * x) + copyGain * loadQuad(&wet[i]);
    };
    const FloatQuad left = mixed(dry.left, copy.left), right = mixed(dry.right, copy.right);
    // Halved first and limited last: no sum of finite samples leaves the range of a float.
    const FloatQuad halfLeft = quadOf(0.5f) * left, halfRight = quadOf(0.5f) * right;
    const FloatQuad mid = halfLeft + halfRight, side = sideGain * (halfLeft - halfRight);
    const FloatQuad whole = quadOf(1.0f), most = quadOf(std::numeric_limits<float>::max());
    storeQuad(math::limitedTo(math::chosen(sideGain, whole, left, mid + side), most), leftOut + i);
    storeQuad(math::limitedTo(math::chosen(sideGain, whole, right, mid - side), most),
              rightOut + i);
}

// mixPart() for the natural width.
void mixPart(const StereoPart &dry, FloatQuad dryChange, FloatQuad copyGain, const StereoPart &copy,
             std::size_t i, float *leftOut, float *rightOut) noexcept {
    const FloatQuad most = quadOf(std::numeric_limits<float>::max());
    const auto mix = [&](const PartOfSide &direct, const PartOfSide &wet, float *to) {
        const FloatQuad x = loadQuad(&direct[i]);
        const FloatQuad sum = (x + dryChange * x) + copyGain * loadQuad(&wet[i]);
        storeQuad(math::limitedTo(sum, most), to + i);
    };
    mix(dry.left, copy.left, leftOut);
    mix(dry.right, copy.right, rightOut);
}

int silenceAtEnd(const StereoPart &part, int count) noexcept {
    int silence = 0;
    while (silence < count && part.left[static_cast<std::size_t>(count - 1 - silence)] == 0.0f &&
           part.right[static_cast<std::size_t>(count - 1 - silence)] == 0.0f)
        ++silence;
    return silence;
}

} // namespace

// The gains of a part in which some of them move.
struct June16th::MovingGains {
    std::array<double, StereoPart::longest> fade;
    PartOfSide mono, dryChange, copy, side;

    void set(std::size_t i, const Gains &gains, bool isStereo) noexcept {
        fade[i] = gains.fade;
        mono[i] = static_cast<float>(gains.mono);
        dryChange[i] = static_cast<float>(gains.dryChange);
        copy[i] = static_cast<float>(gains.copy);
        side[i] = isStereo ? static_cast<float>(gains.side) : 1.0f;
    }
};

// nextGains() for a whole part with the fade at 1: gain by gain, most of them stand still.
void June16th::moveGains(MovingGains &moving, int count, bool isStereo) noexcept {
    const std::size_t samples = static_cast<std::size_t>(count);
    const auto fill = [samples](SmoothedGain &gain, PartOfSide &values, auto valueOf) {
        if (gain.isAtTarget()) {
            values.fill(static_cast<float>(valueOf(gain.next())));
            return;
        }
        for (std::size_t i = 0; i < samples; ++i)
            values[i] = static_cast<float>(valueOf(gain.next()));
    };
    fill(dryGain_, moving.dryChange, [](double gain) { return gain - 1.0; });
    fill(copyGain_, moving.copy,
         [this](double gain) { return wetGain * (config_.wetOnly ? 1.0 : gain); });
    fill(monoShare_, moving.mono, [](double share) { return share; });
    fill(sideGain_, moving.side,
         [isStereo](double gain) { return isStereo ? 1.0 + (gain - 1.0) : 1.0; });
    moving.fade.fill(1.0);
}

// silence: samples without sound at the end of a part of `count`.
void June16th::noteSilence(int silence, int count) noexcept {
    const int total = silence == count ? silentSamples_ + count : silence;
    if (total >= restSamples_ && silentSamples_ < restSamples_)
        copy_.clearRemains();
    silentSamples_ = std::min(total, restSamples_);
}

// addNoise() for a whole part with the fade at 1. false: something moves, nothing was done.
bool June16th::addSteadyNoise(StereoPart &part, int count) noexcept {
    if (!noiseGain_.isAtTarget())
        return false;
    const std::optional<double> gateGain = noiseGate_.steadyGain(count, [&part](int i) {
        const std::size_t k = static_cast<std::size_t>(i);
        return std::max(std::abs(part.left[k]), std::abs(part.right[k]));
    });
    if (!gateGain)
        return false;
    const double level = noiseGain_.next(), gain = level * *gateGain;
    if (gain == 0.0) {
        if (level != 0.0) // as in addNoise(), or the noise would depend on the block size
            noise_.skip(count);
        return true;
    }
    for (std::size_t i = 0; i < static_cast<std::size_t>(count); ++i) {
        const double value = gain * noise_.next();
        part.left[i] = static_cast<float>(part.left[i] + value);
        part.right[i] = static_cast<float>(part.right[i] + value);
    }
    return true;
}

int June16th::processSampled(float *const *io, std::size_t channels, int samples,
                             bool isSteady) noexcept {
    constexpr int longestPart = StereoPart::longest;
    StereoPart dry, copy;
    MovingGains moving;
    const bool hasNoise = !noiseGain_.isAtRest(0.0);
    const bool isStereo = channels == maxChannels;
    const Gains fixed = isSteady ? nextGains() : Gains{};
    const bool hasNaturalWidth = !isStereo || fixed.side == 1.0;

    int start = 0;
    while (start < samples && isRunning_) {
        // At most up to the sample where the copy is cleared.
        const int untilRest = restSamples_ - silentSamples_;
        const int wanted =
            std::min({samples - start, longestPart, untilRest > 0 ? untilRest : longestPart});
        int count = wanted;
        // Settings change between blocks only: a finished fade stays finished in this one.
        const bool isFullyOn = isOn_ && fadePosition_ == fadeLength_ && waitSamples_ == 0;
        if (!isSteady && isFullyOn)
            moveGains(moving, count, isStereo);
        else if (!isSteady)
            for (count = 0; count < wanted; ++count) {
                advanceFade(copy_.isFilled(count));
                if (!isRunning_)
                    break;
                moving.set(static_cast<std::size_t>(count), nextGains(), isStereo);
            }
        const std::size_t frames = static_cast<std::size_t>(count);
        const auto channelAt = [&](std::size_t c) {
            return io[c] != nullptr ? io[c] + start : nullptr;
        };
        float *const left = channelAt(0), *const right = isStereo ? channelAt(1) : nullptr;
        readSamples(left, dry.left, frames);
        readSamples(isStereo ? right : left, dry.right, frames);
        if (isStereo && isSteady && fixed.mono == 1.0)
            setToMono(dry, dry, frames);
        else if (isStereo && !(isSteady && fixed.mono == 0.0))
            for (std::size_t i = 0; i < frames; i += 4)
                blendPart(dry,
                          isSteady ? quadOf(static_cast<float>(fixed.mono))
                                   : loadQuad(&moving.mono[i]),
                          i);
        if (hasNoise && !(isFullyOn && addSteadyNoise(dry, count)))
            for (std::size_t i = 0; i < frames; ++i) {
                Frame frame{dry.left[i], dry.right[i]};
                addNoise(frame, isSteady ? 1.0 : moving.fade[i]);
                dry.left[i] = static_cast<float>(frame[0]);
                dry.right[i] = static_cast<float>(frame[1]);
            }
        if (config_.sumInputToMono)
            setToMono(dry, copy, frames);
        const StereoPart &copied = config_.sumInputToMono ? copy : dry;
        const int silence = silenceAtEnd(copied, count);
        copy_.process(copied, copy, count, lfo_, activeMode_);
        noteSilence(silence, count);
        if (config_.wetOnly)
            dry = {};
        const FloatQuad dryChange = quadOf(static_cast<float>(fixed.dryChange)),
                        copyGain = quadOf(static_cast<float>(fixed.copy)),
                        sideGain = quadOf(isStereo ? static_cast<float>(fixed.side) : 1.0f);
        const bool isDirect = left != nullptr && right != nullptr && frames % 4 == 0;
        float *const leftOut = isDirect ? left : copy.left.data();
        float *const rightOut = isDirect ? right : copy.right.data();
        for (std::size_t i = 0; i < frames; i += 4)
            if (isSteady && hasNaturalWidth)
                mixPart(dry, dryChange, copyGain, copy, i, leftOut, rightOut);
            else if (isSteady)
                mixPart(dry, dryChange, copyGain, sideGain, copy, i, leftOut, rightOut);
            else
                mixPart(dry, loadQuad(&moving.dryChange[i]), loadQuad(&moving.copy[i]),
                        loadQuad(&moving.side[i]), copy, i, leftOut, rightOut);
        if (!isDirect && left != nullptr)
            std::copy_n(copy.left.data(), frames, left);
        if (!isDirect && right != nullptr)
            std::copy_n(copy.right.data(), frames, right);
        start += count;
    }
    if (!isRunning_)
        resetLines();
    return start;
}

June16th::Gains June16th::nextGains() noexcept {
    const double fade = fadeGain();
    const double dryChange = fade * (dryGain_.next() - 1.0);
    const double mixedCopy = copyGain_.next();
    return {fade, dryChange, wetGain * fade * (config_.wetOnly ? 1.0 : mixedCopy),
            fade * monoShare_.next(), 1.0 + fade * (sideGain_.next() - 1.0)};
}

June16th::Frame June16th::processFrame(Frame dry, std::size_t channels,
                                       const Gains &gains) noexcept {
    const bool isStereo = channels == maxChannels;
    if (isStereo && gains.mono != 0.0)
        blendToMono(dry, gains.mono);
    addNoise(dry, gains.fade);
    const double mono = isStereo ? 0.5 * (dry[0] + dry[1]) : dry[0];
    Frame direct{}, out{};
    for (std::size_t c = 0; c < channels; ++c) {
        const double wet =
            lines_[c].processSample(config_.sumInputToMono ? mono : dry[c], lfo_, activeMode_);
        // Spec S5. Written as a change of the input, so that mix 0 % gives the input itself.
        direct[c] = config_.wetOnly ? 0.0 : dry[c] + gains.dryChange * dry[c];
        out[c] = direct[c] + gains.copy * wet;
    }
    lfo_.advance();
    if (isStereo && gains.side != 1.0)
        scaleSide(out, gains.side);
    const bool isValid =
        isFinite(static_cast<float>(out[0])) && isFinite(static_cast<float>(out[1]));
    if (isValid)
        return out;
    resetLines();
    ++stageResetCount_;
    return direct;
}

namespace {

// In place. Most blocks hold finite samples only: then there is nothing to write.
void passSamples(float *samples, int count, bool isMuted) noexcept {
    if (isMuted) {
        std::fill_n(samples, count, 0.0f);
        return;
    }
    FloatQuad check = quadOf(0.0f);
    int i = 0;
    for (; i + 4 <= count; i += 4)
        check = check + quadOf(0.0f) * loadQuad(samples + i);
    if (math::isAllZero(check))
        samples += i, count -= i;
    for (int k = 0; k < count; ++k)
        samples[k] = finiteOrZero(samples[k]);
}

} // namespace

// Off: the output is the input sample itself. The LFO runs on (spec P1): applyMode() makes up for
// the samples counted here.
void June16th::passThrough(float *const *io, std::size_t channels, int start, int end) noexcept {
    for (std::size_t c = 0; c < channels; ++c)
        if (io[c] != nullptr && start < end)
            passSamples(io[c] + start, end - start, config_.wetOnly);
    idleSamples_ += std::max(end - start, 0);
}

} // namespace analog::june_16th
