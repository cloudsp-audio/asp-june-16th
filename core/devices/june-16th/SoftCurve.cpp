#include "devices/june-16th/SoftCurve.h"

#include "components/math/FloatQuad.h"
#include "devices/june-16th/ChipValues.h"
#include "devices/june-16th/CircuitValues.h"

#include <algorithm>

namespace analog::june_16th {

namespace {

using math::FloatQuad;
using math::loadQuad;
using math::quadOf;

// Within -133 dB of tanh up to +9 dBFS and -114 dB above: its 5 / 4 fraction at half the angle,
// doubled in the same division.
FloatQuad softened(FloatQuad input) noexcept {
    constexpr float units = static_cast<float>(fullScaleVolts / chipSoftVolts);
    // From there on the curve is flat.
    const FloatQuad y = math::limitedTo(input * quadOf(0.5f * units), quadOf(3.6f));
    const FloatQuad z = y * y;
    const FloatQuad above = y * (quadOf(945.0f) + z * (quadOf(105.0f) + z));
    const FloatQuad below = quadOf(945.0f) + z * (quadOf(420.0f) + z * quadOf(15.0f));
    return quadOf(2.0f / units) * above * below / (above * above + below * below);
}

// Equal ripple. For the first doubling solved up to 0.375 x the sample rate: within 0.012 dB,
// images below -57 dB. The later ones start with a wider gap: -66, -88 and -83 dB.
template <int pairs> constexpr std::array<float, pairs> taps{};
template <>
constexpr std::array<float, 8> taps<8>{0.630256838f, -0.192691895f, 0.096917897f, -0.052618128f,
                                       0.027800097f, -0.013451658f, 0.005565987f, -0.001779138f};
template <>
constexpr std::array<float, 4> taps<4>{0.610738805f, -0.14464092f, 0.0411369449f, -0.00747437253f};
template <> constexpr std::array<float, 3> taps<3>{0.590408093f, -0.104623776f, 0.0142350515f};
template <> constexpr std::array<float, 2> taps<2>{0.564302826f, -0.0643381161f};

// The values halfway between place pairs - 1 and pairs of `values`, and the three after it.
template <int pairs> FloatQuad halfway(const float *values) noexcept {
    FloatQuad sum = quadOf(0.0f);
    for (std::size_t k = 0; k < pairs; ++k)
        sum = sum + quadOf(taps<pairs>[k]) *
                        (loadQuad(values + pairs - 1 - k) + loadQuad(values + pairs + k));
    return sum;
}

} // namespace

void SoftCurve::reset() noexcept { *this = {}; }

void SoftCurve::take(const float *input, std::size_t count) noexcept {
    for (std::size_t n = 0; n < count; n += 4)
        math::storeQuad(loadQuad(input + n), &input_[kept + n]);
}

void SoftCurve::finish(std::size_t count) noexcept {
    std::copy_n(input_.data() + count, kept, input_.data());
}

void SoftCurve::curveOnce(float *output, std::size_t count) const noexcept {
    const float *const input = input_.data() + kept - delaySamples;
    for (std::size_t n = 0; n < count; n += 4)
        math::storeQuad(softened(loadQuad(input + n)), output + n);
}

void SoftCurve::curveTwice(float *output, std::size_t count) noexcept {
    const float *const input = input_.data() + kept - delaySamples;
    std::array<float, keptChange + longestPart + 4> onSample, between;
    std::copy_n(onSample_.data(), keptChange, onSample.data());
    std::copy_n(between_.data(), keptChange, between.data());
    for (std::size_t n = 0; n < count; n += 4) {
        const FloatQuad x = loadQuad(input + delaySamples + n);
        math::storeQuad(softened(x) - x, &onSample[keptChange + n]);
    }
    for (std::size_t n = 0; n < count; n += 4) {
        const FloatQuad x = halfway<8>(input + n);
        math::storeQuad(softened(x) - x, &between[keptChange + n]);
    }
    for (std::size_t n = 0; n < count; n += 4) {
        const FloatQuad change = quadOf(0.5f) * (loadQuad(&onSample[n]) + halfway<8>(&between[n]));
        math::storeQuad(loadQuad(input + n) + change, output + n);
    }
    std::copy_n(onSample.data() + count, keptChange, onSample_.data());
    std::copy_n(between.data() + count, keptChange, between_.data());
}

void SoftCurve::curveFine(int factor, float *output, std::size_t count) noexcept {
    const float *const newest = input_.data() + kept;
    std::array<float, longestPart + 4> change;
    if (factor == 4)
        fine4_.process(newest, change.data(), count);
    else if (factor == 8)
        fine8_.process(newest, change.data(), count);
    else
        fine16_.process(newest, change.data(), count);
    for (std::size_t n = 0; n < count; n += 4)
        math::storeQuad(loadQuad(&input_[n]) + loadQuad(&change[n]), output + n);
}

void SoftCurve::Curve::process(const float *input, float *change, std::size_t count) noexcept {
    for (std::size_t n = 0; n < count; n += 4) {
        const FloatQuad x = loadQuad(input + n);
        math::storeQuad(softened(x) - x, change + n);
    }
}

template <int pairs, typename Inner, int pad, std::size_t longest>
void SoftCurve::Doubled<pairs, Inner, pad, longest>::process(const float *input, float *change,
                                                             std::size_t count) noexcept {
    std::array<float, kept + longest + 4> source;
    std::copy_n(input_.data(), kept, source.data());
    std::copy_n(input, count, source.data() + kept);
    std::fill_n(source.data() + kept + count, 4, 0.0f);
    std::array<float, 2 * longest + 8> doubled{};
    std::array<float, 2 * longest + 8> doubledChange;
    for (std::size_t n = 0; n < count; n += 4) {
        std::array<float, 4> between;
        math::storeQuad(halfway<pairs>(&source[n]), between.data());
        for (std::size_t k = 0; k < 4; ++k) {
            doubled[2 * (n + k)] = source[pairs - 1 + n + k];
            doubled[2 * (n + k) + 1] = between[k];
        }
    }
    inner_.process(doubled.data(), doubledChange.data(), 2 * count);
    std::array<float, keptEven + longest + 4> even;
    std::array<float, keptOdd + longest + 4> odd;
    std::copy_n(even_.data(), keptEven, even.data());
    std::copy_n(odd_.data(), keptOdd, odd.data());
    for (std::size_t n = 0; n < count; ++n) {
        even[keptEven + n] = doubledChange[2 * n];
        odd[keptOdd + n] = doubledChange[2 * n + 1];
    }
    std::fill_n(even.data() + keptEven + count, 4, 0.0f);
    std::fill_n(odd.data() + keptOdd + count, 4, 0.0f);
    for (std::size_t n = 0; n < count; n += 4)
        math::storeQuad(quadOf(0.5f) * (loadQuad(&even[n]) + halfway<pairs>(&odd[n])), change + n);
    std::copy_n(source.data() + count, kept, input_.data());
    std::copy_n(even.data() + count, keptEven, even_.data());
    std::copy_n(odd.data() + count, keptOdd, odd_.data());
}

} // namespace analog::june_16th
