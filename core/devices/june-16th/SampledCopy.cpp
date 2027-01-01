#include "devices/june-16th/SampledCopy.h"

#include "components/math/FloatQuad.h"
#include "devices/june-16th/CircuitValues.h"
#include "devices/june-16th/DelayLaw.h"
#include "devices/june-16th/FilterModes.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstring>
#include <numbers>
#include <stdexcept>
#include <tuple>

namespace analog::june_16th {

namespace {

// Solved at 48 kHz from the tone of WetLine with its own post-filter in I+II, for every delay:
// within 0.2 dB up to 15 kHz.
constexpr double copyGain = 1.15729; // without the 47 / 39 and the Mix law's copy scale
constexpr double chipGainDb = 3.4;   // the setting that copyGain belongs to
constexpr double bassHz = 2.2;
constexpr double pairHz = 6474.69;
constexpr double pairQ = 0.54927;

constexpr int valuesAfter = SampledCopy::readValues / 2; // younger than the place, the rest older

// The delay ranges in CircuitValues.h are those of the chip alone.
constexpr double filterLagSeconds = 0.0712e-3;

// A slower chip clock holds each value longer and loses more treble: loss x (the values one
// step before and after it - 2 x the value) is added to each value read, with loss = c0 + c1 x + c2
// x^2 at a chip delay of x ms.
struct TrebleLoss {
    double c0, c1, c2;
};
constexpr TrebleLoss slowLoss{-0.00533137, 0.0138806, 0.00454808}; // I and II
constexpr TrebleLoss fastLoss{0.08168, 0.013908, 0.0};             // I+II
constexpr double solvedRate = 48000.0; // the values above lie one sample of this rate apart

double matchHzOf(double sampleRate) noexcept { return std::min(12000.0, 0.4 * sampleRate); }

constexpr double glideSeconds = 0.015;
constexpr double factorFadeSeconds = 0.01;
constexpr double longestDelaySeconds = 1.0; // more than any

// The signal in front of the bass cut, +60 dBFS. Without a limit a huge input would stay in that
// slow filter for many seconds, or overflow for good.
constexpr double inputLimit = 1000.0;

constexpr std::size_t lineSpare = 128; // values between two moves to the front

double gainAt(const FilterModes &modes, double hz) noexcept {
    const std::complex<double> s(0.0, 2.0 * std::numbers::pi * hz);
    std::complex<double> sum = 0.0;
    for (std::size_t i = 0; i < static_cast<std::size_t>(modes.realCount); ++i)
        sum += modes.realResidue[i] / (s - modes.realPole[i]);
    for (std::size_t i = 0; i < static_cast<std::size_t>(modes.pairCount); ++i)
        sum += modes.pairResidue[i] / (s - modes.pairPole[i]) +
               std::conj(modes.pairResidue[i]) / (s - std::conj(modes.pairPole[i]));
    return std::abs(sum);
}

// What another output resistance of the chip changes, close at both frequencies.
struct Loading {
    double gain = 1.0, lossChange = 0.0;
};

Loading loadingOf(double ohms) {
    constexpr double lowHz = 1000.0, highHz = 7000.0, usualLoss = 0.08;
    const auto usual = solvePostFilter(averageCapacitors, averageChipOutputOhms);
    const auto changed = solvePostFilter(averageCapacitors, ohms);
    if (!usual || !changed)
        throw std::runtime_error("SampledCopy: a filter has no stable solution");
    const double low = gainAt(*changed, lowHz) / gainAt(*usual, lowHz);
    const double high = gainAt(*changed, highHz) / gainAt(*usual, highHz);
    const double sine = std::sin(std::numbers::pi * highHz / solvedRate);
    const double part = 4.0 * sine * sine;
    return {low, (1.0 - high / low) * (1.0 - usualLoss * part) / part};
}

} // namespace

double SampledCopy::Section::delaySamples() const noexcept {
    return b1 / (b0 + b1) - (a1 + 2.0 * a2) / (1.0 + a1 + a2);
}

double SampledCopy::Section::gainAt(double hz, double sampleRate) const noexcept {
    const std::complex<double> z = std::polar(1.0, -2.0 * std::numbers::pi * hz / sampleRate);
    return std::abs((b0 + b1 * z) / (1.0 + z * (a1 + z * a2)));
}

// The poles of the analog filter and its gain at 0 Hz; the zero sets the gain at the corner.
SampledCopy::Section SampledCopy::pairSection(double hz, double q, double sampleRate) noexcept {
    const double w = 2.0 * std::numbers::pi * hz / sampleRate;
    const double damping = 0.5 / q;
    const double radius = std::exp(-damping * w);
    const double a1 = -2.0 * radius * std::cos(w * std::sqrt(1.0 - damping * damping));
    const double a2 = radius * radius;
    const double sine = std::sin(0.5 * w);
    const double p1 = sine * sine, p0 = 1.0 - p1;
    const double sum = 1.0 + a1 + a2, difference = 1.0 - a1 + a2;
    const double atCorner =
        q * q * (sum * sum * p0 + difference * difference * p1 - 16.0 * a2 * p0 * p1);
    const double other = std::sqrt(std::max((atCorner - sum * sum * p0) / p1, 0.0));
    return {0.5 * (sum + other), 0.5 * (sum - other), a1, a2};
}

// The filter was solved at one rate. At any other the zero gives it the same gain as there at a
// frequency in the upper treble.
void SampledCopy::solvePair(double sampleRate) noexcept {
    const double matchHz = matchHzOf(sampleRate);
    pair_ = pairSection(std::min(pairHz, 0.5 * sampleRate), pairQ, sampleRate);
    if (sampleRate == solvedRate)
        return;
    const double wanted = pairSection(pairHz, pairQ, solvedRate).gainAt(matchHz, solvedRate) /
                          Section{1.0, 0.0, pair_.a1, pair_.a2}.gainAt(matchHz, sampleRate);
    const double sine = std::sin(std::numbers::pi * matchHz / sampleRate);
    const double sum = 1.0 + pair_.a1 + pair_.a2, p1 = sine * sine;
    const double difference =
        std::sqrt(std::max((wanted * wanted - sum * sum * (1.0 - p1)) / p1, 0.0));
    pair_.b0 = 0.5 * (sum + difference);
    pair_.b1 = 0.5 * (sum - difference);
}

// (b0 + b1 z) / (1 + a1 z + a2 z^2), above and below times 1 - a1 z + a2 z^2, then the same once
// more: only z^4 and z^8 are left below.
void SampledCopy::solveCut() noexcept {
    std::array<double, cutTaps> above{pair_.b0 * gain_, pair_.b1 * gain_};
    const auto multiply = [&above](double c1, double c2, std::size_t distance) {
        for (std::size_t i = cutTaps; i-- > 0;)
            above[i] += (i >= distance ? c1 * above[i - distance] : 0.0) +
                        (i >= 2 * distance ? c2 * above[i - 2 * distance] : 0.0);
    };
    multiply(-pair_.a1, pair_.a2, 1);
    const double middle = 2.0 * pair_.a2 - pair_.a1 * pair_.a1, last = pair_.a2 * pair_.a2;
    multiply(-middle, last, 2);
    for (std::size_t i = 0; i < cutTaps; ++i)
        cut_.now[i] = static_cast<float>(above[i]);
    cut_.back4 = static_cast<float>(2.0 * last - middle * middle);
    cut_.back8 = static_cast<float>(last * last);
}

namespace {

// The least squared read error below 0.357 x the sample rate, where the sound of the copy is,
// weighted with the treble cut at 44.1 kHz; exact for a constant and for a straight line. The
// factors of the four oldest values are even(t^2) + t x odd(t^2) at t samples after the middle of
// the eight, those of the others the same in reverse order with -t. Solved for t up to 0.65.
using FactorTerms = std::array<std::array<float, 4>, 3>;
constexpr FactorTerms evenTerms{{{-0.0130968282f, 0.056751389f, -0.162477589f, 0.618823028f},
                                 {0.0613908581f, -0.262497164f, 0.708382949f, -0.507276642f},
                                 {-0.0357944949f, 0.141269891f, -0.232952222f, 0.127476827f}}};
constexpr FactorTerms oddTerms{{{0.00306275279f, -0.0205330604f, 0.10464271f, -1.2327021f},
                                {-0.0142717918f, 0.0944835706f, -0.45425997f, 0.9902646f},
                                {0.00807509126f, -0.0493668073f, 0.142666079f, -0.237689839f}}};
constexpr double farthest = 0.75;

struct FactorQuads {
    math::FloatQuad older, younger;
};

// fraction: 0 to 1, how much older the place is than the younger one of the middle two values.
FactorQuads factorsAt(double fraction) noexcept {
    using namespace math;
    const float t = static_cast<float>(std::clamp(0.5 - fraction, -farthest, farthest));
    const FloatQuad place = quadOf(t), square = quadOf(t * t);
    const auto sumOf = [square](const FactorTerms &terms) {
        return loadQuad(terms[0].data()) +
               square * (loadQuad(terms[1].data()) + square * loadQuad(terms[2].data()));
    };
    const FloatQuad even = sumOf(evenTerms), odd = place * sumOf(oddTerms);
    return {even + odd, reversed(even - odd)};
}

} // namespace

// The factors for the end of a stretch, from those of its start.
void SampledCopy::solveSide(SideStretch &side, double start, double end,
                            float samplesInverse) noexcept {
    using namespace math;
    const int whole = static_cast<int>(0.5 * (start + end));
    FactorQuads before{loadQuad(side.end.data()), loadQuad(side.end.data() + 4)};
    if (whole != side.whole)
        before = factorsAt(start - whole);
    side.whole = whole;
    const FactorQuads after = factorsAt(end - whole);
    const FloatQuad perSample = quadOf(samplesInverse);
    storeQuad(before.older, side.start.data());
    storeQuad(before.younger, side.start.data() + 4);
    storeQuad(perSample * (after.older - before.older), side.step.data());
    storeQuad(perSample * (after.younger - before.younger), side.step.data() + 4);
    storeQuad(after.older, side.end.data());
    storeQuad(after.younger, side.end.data() + 4);
}

void SampledCopy::prepare(const June16thConfig &config, double sampleRate) {
    const Loading loading = config.chipOutputOhms ? loadingOf(*config.chipOutputOhms) : Loading{};
    lossSpan_ = static_cast<std::size_t>(
        std::clamp(std::round(sampleRate / solvedRate), 1.0, static_cast<double>(longestSpan)));
    solvePair(sampleRate);
    const double keep = std::exp(-2.0 * std::numbers::pi * bassHz / sampleRate);
    for (std::size_t i = 0; i < 4; ++i)
        bassSteps_[i] = static_cast<float>((1.0 - keep) * std::pow(keep, 3.0 - i));
    bassKeep4_ = std::pow(keep, 4.0);
    gain_ = loading.gain * copyGain * std::pow(10.0, (config.chipGainDb - chipGainDb) / 20.0);
    solveCut();
    const double lag = SoftCurve::delaySamples + pair_.delaySamples() + lossSpan_;
    double longest = 0.0, shortest = longestDelaySeconds * sampleRate;
    for (const Mode mode : {Mode::off, Mode::one, Mode::two, Mode::oneAndTwo}) {
        const ClockLaw law = clockLaw(Side::left, mode, config.revision, config.singleFastCopy);
        const double half = law.half * sampleRate;
        // Below about 20 kHz the filters alone take longer than the shortest delay of I+II: there
        // the whole movement lies later, so that nothing is read before it is written.
        const double middle = std::max((law.middle + filterLagSeconds) * sampleRate - lag,
                                       std::abs(half) + valuesAfter);
        const double shift = law.middle * sampleRate - middle, perSample = 1000.0 / sampleRate;
        const TrebleLoss &loss = mode == Mode::oneAndTwo ? fastLoss : slowLoss;
        const double scale = std::pow(
            std::sin(std::numbers::pi * matchHzOf(sampleRate) / solvedRate) /
                std::sin(std::numbers::pi * matchHzOf(sampleRate) * lossSpan_ / sampleRate),
            2.0);
        // The chip's delay is the sum of the clock periods while a value passes: the mean of the
        // movement over that time, so its corners are round. A lag of half that time comes close.
        const double follow = 1.0 - std::exp(-2.0 / (law.middle * sampleRate));
        delayLaws_[static_cast<std::size_t>(mode)] = {
            middle,
            half,
            follow,
            1.0 - std::pow(1.0 - follow, longestStretch),
            scale * (loss.c0 + loading.lossChange +
                     shift * perSample * (loss.c1 + shift * perSample * loss.c2)),
            scale * perSample * (loss.c1 + 2.0 * shift * perSample * loss.c2),
            scale * perSample * perSample * loss.c2};
        longest = std::max(longest, middle + std::abs(half));
        shortest = std::min(shortest, middle - std::abs(half));
    }
    // The finer factors come later out of their filters: only where no delay is that short.
    constexpr int fineLag = SoftCurve::fineDelaySamples - SoftCurve::delaySamples;
    canBeFine_ = shortest >= valuesAfter + fineLag;
    shortestDelay_ = valuesAfter + (canBeFine_ ? fineLag : 0);
    factorFade_ = std::max(1, static_cast<int>(factorFadeSeconds * sampleRate));
    // A glide that keeps the speed of the last one can swing a little further.
    longestDelay_ = static_cast<std::size_t>(1.25 * longest) + 2 + valuesAfter;
    for (std::vector<float> &line : lines_)
        line.assign(longestDelay_ + 1 + lineSpare + StereoPart::longest + longestStretch, 0.0f);
    equalAfter_ = longestDelay_ + 1 + 2 * SoftCurve::longestPart;
    glideLength_ = glideSeconds * sampleRate;
    settledAge_ = 2.0 * glideLength_;
    reset();
}

void SampledCopy::reset() noexcept {
    clearRemains();
    position_ = longestDelay_ + 1;
    filledCount_ = 0;
    glide_ = {};
    glideAge_ = settledAge_;
    hasDelay_ = false;
    stretchAge_ = stretchLength_;
    for (SideStretch &side : stretches_)
        side.whole = -1;
    const int factor = canBeFine_ ? wantedFactor_ : std::min(wantedFactor_, 2);
    otherFactor_ = factor == 2 ? otherFactor_ : factor;
    factorPlace_ = factor == 2 ? 0 : factorFade_;
    factorWait_ = 0;
    factorPart_.isTwice = factor == 2;
    factorPart_.isOther = factor != 2;
}

// Not the movement: it runs on through the silence.
void SampledCopy::clearRemains() noexcept {
    states_ = {};
    for (std::vector<float> &line : lines_)
        std::fill(line.begin(), line.end(), 0.0f);
    for (SoftCurve &curve : curves_)
        curve.reset();
    equalCount_ = equalAfter_;
    isShared_ = isBassShared_ = true;
}

// A raised cosine. The second part keeps the speed of a glide that this one interrupts.
std::array<double, 2> SampledCopy::glideLeft() const noexcept {
    if (glideAge_ >= glideLength_)
        return {};
    const double place = glideAge_ / glideLength_, rest = 1.0 - place;
    const double part = 0.5 + 0.5 * std::cos(std::numbers::pi * place);
    const double speedPart = glideAge_ * rest * rest;
    return {glide_.start[0] * part + glide_.speed[0] * speedPart,
            glide_.start[1] * part + glide_.speed[1] * speedPart};
}

std::array<double, 2> SampledCopy::glideSpeed() const noexcept {
    if (glideAge_ >= glideLength_)
        return {};
    const double place = glideAge_ / glideLength_;
    const double part = -0.5 * std::numbers::pi / glideLength_ * std::sin(std::numbers::pi * place);
    const double speedPart = (1.0 - place) * (1.0 - 3.0 * place);
    return {glide_.start[0] * part + glide_.speed[0] * speedPart,
            glide_.start[1] * part + glide_.speed[1] * speedPart};
}

void SampledCopy::startGlide(const Lfo &lfo, Mode oldMode, Mode newMode) noexcept {
    const DelayLaw &from = delayLaws_[static_cast<std::size_t>(oldMode)];
    const DelayLaw &to = delayLaws_[static_cast<std::size_t>(newMode)];
    const double middle = from.middle - to.middle;
    const double swing = (from.half - to.half) * lfo.valueAt(0.0);
    const std::array<double, 2> left = glideLeft();
    glide_ = {{left[0] + middle + swing, left[1] + middle - swing}, glideSpeed(), follow_};
    glideAge_ = 0.0;
}

void SampledCopy::process(const StereoPart &input, StereoPart &copy, int count, Lfo &lfo,
                          Mode mode) noexcept {
    const std::size_t frames = static_cast<std::size_t>(count);
    store(input, frames);
    Shaped shaped;
    read(shaped, frames, lfo, mode);
    cutTreble(shaped, copy, frames);
    position_ += frames;
    filledCount_ = std::min(filledCount_ + frames, longestDelay_);
}

// The low-pass that is taken away has its feedback from 4 samples before: four samples at once.
void SampledCopy::cutBass(BassState &state, const float *input, float *high,
                          std::size_t count) const noexcept {
    using namespace math;
    std::array<float, 4 + StereoPart::longest> source;
    std::array<double, 4 + StereoPart::longest> bass;
    storeQuad(loadQuad(state.input.data()), source.data());
    std::copy_n(state.low.data(), 4, bass.data());
    const FloatQuad limit = quadOf(static_cast<float>(inputLimit));
    const FloatQuad step0 = quadOf(bassSteps_[0]), step1 = quadOf(bassSteps_[1]),
                    step2 = quadOf(bassSteps_[2]), step3 = quadOf(bassSteps_[3]);
    const DoublePair keep = splat(bassKeep4_);
    DoublePair lower = pairOf(bass[0], bass[1]), upper = pairOf(bass[2], bass[3]);
    // In a loop of its own: a value read back right after it was written costs a long wait.
    for (std::size_t n = 0; n < count; n += 4)
        storeQuad(limitedTo(loadQuad(input + n), limit), &source[4 + n]);
    for (std::size_t n = 0; n < count; n += 4) {
        const float *const from = &source[n];
        const FloatQuad change = (step0 * loadQuad(from) + step1 * loadQuad(from + 1)) +
                                 (step2 * loadQuad(from + 2) + step3 * loadQuad(from + 3));
        lower = keep * lower + lowerOf(change);
        upper = keep * upper + upperOf(change);
        storePair(lower, &bass[4 + n]);
        storePair(upper, &bass[6 + n]);
        storeQuad(loadQuad(from + 4) - quadOf(lower, upper), high + n);
    }
    std::copy_n(source.data() + count, 4, state.input.data());
    std::copy_n(bass.data() + count, 4, state.low.data());
}

// Which factors run in this part.
void SampledCopy::moveFactor(std::size_t count) noexcept {
    const int wanted = canBeFine_ ? wantedFactor_ : std::min(wantedFactor_, 2);
    const bool isAtTwo = factorPlace_ == 0 && factorWait_ == 0;
    if (wanted == 2 ? isAtTwo
                    : (wanted == otherFactor_ && factorPlace_ == factorFade_ && factorWait_ == 0)) {
        factorPart_.isTwice = wanted == 2;
        factorPart_.isOther = wanted != 2;
        return;
    }
    if (factorPlace_ == 0 && wanted != 2 && wanted != otherFactor_)
        otherFactor_ = wanted, factorPart_.isOther = false;
    const int way = wanted == otherFactor_ ? 1 : -1;
    if (!factorPart_.isTwice || !factorPart_.isOther)
        factorWait_ = SoftCurve::fineDelaySamples + static_cast<int>(SoftCurve::longestPart);
    factorPart_.isTwice = factorPart_.isOther = true;
    for (std::size_t n = 0; n < count; ++n) {
        if (factorWait_ > 0)
            --factorWait_;
        else
            factorPlace_ = std::clamp(factorPlace_ + way, 0, factorFade_);
        factorPart_.share[n] = static_cast<float>(factorPlace_) / static_cast<float>(factorFade_);
    }
}

void SampledCopy::curve(std::size_t side, const float *high, std::size_t count) noexcept {
    SoftCurve &curve = curves_[side];
    float *const line = lines_[side].data() + position_;
    curve.take(high, count);
    if (factorPart_.isTwice)
        curve.curveTwice(line, count);
    if (factorPart_.isOther) {
        std::array<float, StereoPart::longest + 4> other;
        float *to = line;
        if (otherFactor_ == 1) {
            curve.curveOnce(other.data(), count);
        } else {
            curve.curveFine(otherFactor_, other.data(), count);
            to -= SoftCurve::fineDelaySamples - SoftCurve::delaySamples;
        }
        if (!factorPart_.isTwice)
            std::copy_n(other.data(), count, to);
        else
            for (std::size_t n = 0; n < count; ++n) {
                const float share = factorPart_.share[n];
                to[n] = share == 1.0f ? other[n] : to[n] + share * (other[n] - to[n]);
            }
    }
    curve.finish(count);
}

void SampledCopy::store(const StereoPart &input, std::size_t count) noexcept {
    const std::size_t kept = longestDelay_ + 1;
    if (position_ + count + longestStretch > lines_[0].size()) {
        for (std::size_t side = 0; side < (isShared_ ? 1u : 2u); ++side)
            std::copy_n(lines_[side].data() + (position_ - kept), kept, lines_[side].data());
        position_ = kept;
    }
    const auto areEqual = [count](const StereoPart &part) {
        return std::memcmp(part.left.data(), part.right.data(), count * sizeof(float)) == 0;
    };
    StereoPart high;
    const BassState before = states_[0].bass;
    cutBass(states_[0].bass, input.left.data(), high.left.data(), count);
    // With mono input one side is enough, as soon as the other would hold the same.
    bool isEqual = isBassShared_ && areEqual(input);
    if (!isEqual) {
        if (isBassShared_)
            states_[1].bass = before;
        cutBass(states_[1].bass, input.right.data(), high.right.data(), count);
        isBassShared_ = states_[0].bass == states_[1].bass;
        isEqual = areEqual(high);
    }
    moveFactor(count);
    if (isShared_ && !isEqual) {
        std::copy_n(lines_[0].data() + (position_ - kept), kept,
                    lines_[1].data() + (position_ - kept));
        curves_[1] = curves_[0];
        isShared_ = false;
    }
    equalCount_ = isEqual ? std::min(equalCount_ + count, equalAfter_) : 0;
    curve(0, high.left.data(), count);
    if (!isShared_)
        curve(1, (isEqual ? high.left : high.right).data(), count);
    isShared_ = isShared_ || equalCount_ == equalAfter_;
}

// The delay wanted at the present phase and the way to it.
void SampledCopy::moveStretch(LfoRun &movement, Mode mode) noexcept {
    using math::DoublePair;
    using math::splat;
    const DelayLaw &law = delayLaws_[static_cast<std::size_t>(mode)];
    double phase = movement.phase;
    const auto wantedNow = [&] {
        const double value =
            law.half * (phase < movement.corner ? movement.rise : movement.fall).at(phase);
        const std::array<double, 2> left = glideLeft();
        // One glide after another can swing past both ends.
        return math::clampPair(
            math::pairOf(law.middle + value + left[0], law.middle - value + left[1]),
            splat(shortestDelay_), splat(static_cast<double>(longestDelay_ - valuesAfter)));
    };
    const auto lossOf = [&law](DoublePair delay) {
        return splat(law.loss0) + delay * (splat(law.loss1) + delay * splat(law.loss2));
    };
    if (!hasDelay_) {
        delayEnd_ = wantedNow();
        lossEnd_ = lossOf(delayEnd_);
        hasDelay_ = true;
    }
    // The delay follows late: it still moves fast for a while after the glide itself.
    const bool isGliding = glideAge_ < settledAge_;
    stretchLength_ = isGliding ? 1 : longestStretch;
    stretchAge_ = 0;
    follow_ = law.follow;
    if (isGliding) {
        // It moves along: with a sudden change the speed would jump.
        const double whole = std::numbers::pi * std::min(glideAge_ / glideLength_, 1.0);
        follow_ += (glide_.follow - law.follow) * (0.5 + 0.5 * std::cos(whole));
        glideAge_ += 1.0;
    }
    phase += movement.increment * stretchLength_;
    phase = phase >= 1.0 ? phase - 1.0 : phase;
    movement.phase = phase;
    const DoublePair follow = splat(isGliding ? follow_ : law.followStretch);
    delayStart_ = delayEnd_;
    lossStart_ = lossEnd_;
    delayEnd_ = delayEnd_ + follow * (wantedNow() - delayEnd_);
    lossEnd_ = lossEnd_ + follow * (lossOf(delayEnd_) - lossEnd_);
    const DoublePair step = splat(1.0 / stretchLength_) * (lossEnd_ - lossStart_);
    math::writeFloats(lossStart_, &stretches_[0].loss, &stretches_[1].loss);
    math::writeFloats(step, &stretches_[0].lossStep, &stretches_[1].lossStep);
}

void SampledCopy::solveStretch() noexcept {
    using math::leftOf, math::rightOf;
    const float perSample = 1.0f / static_cast<float>(stretchLength_);
    solveSide(stretches_[0], leftOf(delayStart_), leftOf(delayEnd_), perSample);
    solveSide(stretches_[1], rightOf(delayStart_), rightOf(delayEnd_), perSample);
}

namespace {

constexpr std::array<float, 16> places{0.0f, 1.0f, 2.0f,  3.0f,  4.0f,  5.0f,  6.0f,  7.0f,
                                       8.0f, 9.0f, 10.0f, 11.0f, 12.0f, 13.0f, 14.0f, 15.0f};

// `quads` groups of four values, the first one from the place of `oldest` on. age: of the first
// value in its stretch. Every sum has its own name: as an array it would go through memory at each
// step.
template <int quads, typename Factors>
void readLine(const float *oldest, const Factors &start, const Factors &step, float age,
              float *to) noexcept {
    using namespace math;
    FloatQuad still0 = quadOf(0.0f), still1 = still0, still2 = still0, still3 = still0;
    FloatQuad moving0 = still0, moving1 = still0, moving2 = still0, moving3 = still0;
    const auto addValue = [&](std::size_t k) {
        const FloatQuad startFactor = quadOf(start[k]), stepFactor = quadOf(step[k]);
        const auto add = [&](std::size_t offset, FloatQuad &still, FloatQuad &moving) {
            const FloatQuad values = loadQuad(oldest + k + offset);
            still = still + startFactor * values;
            moving = moving + stepFactor * values;
        };
        add(0, still0, moving0);
        if constexpr (quads > 1)
            add(4, still1, moving1);
        if constexpr (quads > 2) {
            add(8, still2, moving2);
            add(12, still3, moving3);
        }
    };
    static_assert(std::tuple_size_v<Factors> == 8);
    addValue(0), addValue(1), addValue(2), addValue(3);
    addValue(4), addValue(5), addValue(6), addValue(7);
    const FloatQuad ages = quadOf(age);
    const auto store = [&](std::size_t offset, FloatQuad still, FloatQuad moving) {
        storeQuad(still + (ages + loadQuad(&places[offset])) * moving, to + offset);
    };
    store(0, still0, moving0);
    if constexpr (quads > 1)
        store(4, still1, moving1);
    if constexpr (quads > 2) {
        store(8, still2, moving2);
        store(12, still3, moving3);
    }
}

} // namespace

void SampledCopy::read(Shaped &shaped, std::size_t count, Lfo &lfo, Mode mode) noexcept {
    using namespace math;
    const std::size_t kept = 2 * lossSpan_;
    std::array<std::array<float, 2 * longestSpan + StereoPart::longest + longestStretch>, 2> values;
    const std::array<float *, 2> outputs{shaped.left.data(), shaped.right.data()};
    for (std::size_t side = 0; side < 2; ++side) {
        std::copy_n(states_[side].read.data(), kept, values[side].data());
        std::copy_n(states_[side].shaped.data(), cutTaps, outputs[side]);
    }
    LfoRun movement = lfo.run();
    for (std::size_t n = 0; n < count;) {
        if (stretchAge_ >= stretchLength_) {
            moveStretch(movement, mode);
            solveStretch();
        }
        // A whole stretch, less at the end of the part. What lies past `length` is overwritten or
        // never used.
        const std::size_t length =
            std::min(count - n, static_cast<std::size_t>(stretchLength_ - stretchAge_));
        const float age = static_cast<float>(stretchAge_);
        for (std::size_t side = 0; side < 2; ++side) {
            const SideStretch &stretch = stretches_[side];
            const float *const oldest =
                lines_[isShared_ ? 0 : side].data() + (position_ + n - valuesAfter - stretch.whole);
            float *const read = values[side].data() + kept + n;
            if (length > 8)
                readLine<4>(oldest, stretch.start, stretch.step, age, read);
            else if (length > 4)
                readLine<2>(oldest, stretch.start, stretch.step, age, read);
            else
                readLine<1>(oldest, stretch.start, stretch.step, age, read);
            const FloatQuad loss = quadOf(stretch.loss), lossStep = quadOf(stretch.lossStep);
            for (std::size_t k = 0; k < length; k += 4)
                storeQuad(loss + (quadOf(age) + loadQuad(&places[k])) * lossStep,
                          outputs[side] + cutTaps + n + k);
        }
        n += length;
        stretchAge_ += static_cast<int>(length);
    }
    lfo.takePhase(movement.phase);
    for (std::size_t side = 0; side < 2; ++side) {
        const float *const oldest = values[side].data();
        float *const output = outputs[side] + cutTaps; // holds the loss until now
        for (std::size_t n = 0; n < count; n += 4) {
            const FloatQuad middle = loadQuad(oldest + lossSpan_ + n);
            const FloatQuad around = loadQuad(oldest + n) + loadQuad(oldest + kept + n);
            storeQuad(middle + loadQuad(output + n) * (around - (middle + middle)), output + n);
        }
        std::copy_n(values[side].data() + count, kept, states_[side].read.data());
        std::copy_n(outputs[side] + count, cutTaps, states_[side].shaped.data());
    }
}

void SampledCopy::rest(int samples, Lfo &lfo, Mode mode) noexcept {
    LfoRun movement = lfo.run();
    for (int left = samples; left > 0;) {
        if (stretchAge_ >= stretchLength_)
            moveStretch(movement, mode);
        const int length = std::min(left, stretchLength_ - stretchAge_);
        left -= length;
        stretchAge_ += length;
    }
    lfo.takePhase(movement.phase);
    for (SideStretch &side : stretches_)
        side.whole = -1;
    if (stretchAge_ < stretchLength_)
        solveStretch(); // otherwise read() does it
    filledCount_ = std::min(filledCount_ + static_cast<std::size_t>(samples), longestDelay_);
}

void SampledCopy::cutTreble(const Shaped &shaped, StereoPart &copy, std::size_t count) noexcept {
    using namespace math;
    std::array<std::array<float, cutTaps + StereoPart::longest + 4>, 2> outputs;
    for (std::size_t side = 0; side < 2; ++side)
        std::copy_n(states_[side].copy.data(), cutTaps, outputs[side].data());
    float *const left = outputs[0].data() + cutTaps, *const right = outputs[1].data() + cutTaps;
    const FloatQuad back4 = quadOf(cut_.back4), back8 = quadOf(cut_.back8);
    const auto sumOf = [this](const float *newest) {
        const auto tap = [&](std::size_t k) { return quadOf(cut_.now[k]) * loadQuad(newest - k); };
        return ((tap(0) + tap(1)) + (tap(2) + tap(3))) + ((tap(4) + tap(5)) + (tap(6) + tap(7)));
    };
    FloatQuad left8 = loadQuad(left - 8), left4 = loadQuad(left - 4);
    FloatQuad right8 = loadQuad(right - 8), right4 = loadQuad(right - 4);
    for (std::size_t n = 0; n < count; n += 4) {
        const FloatQuad nextLeft =
            (sumOf(shaped.left.data() + cutTaps + n) - back8 * left8) - back4 * left4;
        const FloatQuad nextRight =
            (sumOf(shaped.right.data() + cutTaps + n) - back8 * right8) - back4 * right4;
        left8 = left4, left4 = nextLeft;
        right8 = right4, right4 = nextRight;
        storeQuad(nextLeft, left + n);
        storeQuad(nextRight, right + n);
        storeQuad(nextLeft, &copy.left[n]);
        storeQuad(nextRight, &copy.right[n]);
    }
    for (std::size_t side = 0; side < 2; ++side)
        std::copy_n(outputs[side].data() + count, cutTaps, states_[side].copy.data());
}

} // namespace analog::june_16th
