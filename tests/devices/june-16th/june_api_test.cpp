// Plan june-16th-A-T03: parameter table, clamping, unknown IDs, configuration, channels, latency
// and tail. D-373 added Mix and Noise; the new configuration fields are in june_average_test.cpp.
#include "common/DeviceHarness.h"
#include "devices/june-16th/DelayLaw.h"
#include "devices/june-16th/June16th.h"
#include "devices/june-16th/June16thConfig.h"
#include "devices/june-16th/June16thParameters.h"
#include "devices/june-16th/JuneMix.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <string_view>
#include <utility>

using analog::june_16th::June16th;
using analog::june_16th::June16thConfig;
using analog::june_16th::parameterCount;
using analog::june_16th::parameterInfo;
using analog::june_16th::Revision;
using analog_test::bitIdentical;
using analog_test::Buffer;
using analog_test::Channel;
using analog_test::dbToGain;
using analog_test::gainToDb;
using analog_test::samplesFor;

namespace {

constexpr double kRate = 48000.0;
constexpr double kNan = std::numeric_limits<double>::quiet_NaN();
constexpr double kInfinity = std::numeric_limits<double>::infinity();
constexpr std::string_view kMode = "chorus_mode";
constexpr std::string_view kMix = "mix";
constexpr std::string_view kNoise = "noise";
constexpr std::string_view kGate = "noise_gate";
constexpr std::string_view kMono = "mono_input";
constexpr std::string_view kWidth = "width";

Buffer noiseInput(int channels) {
    analog_test::Rng rng(0xC1A3);
    Buffer out;
    for (int c = 0; c < channels; ++c)
        out.push_back(analog_test::whiteNoise(rng, 24000, 0.1));
    return out;
}

Buffer renderPrepared(June16th &device, const Buffer &input) {
    return analog_test::render(device, input, analog_test::fixedSchedule(input[0].size(), 64));
}

Buffer renderMode(double mode, const Buffer &input, const June16thConfig &config = {},
                  double mono = 1.0) {
    June16th device(config);
    REQUIRE(device.setParameter(kMode, mode));
    REQUIRE(device.setParameter(kMono, mono));
    device.prepare(kRate, 512, static_cast<int>(input.size()));
    Buffer out = renderPrepared(device, input);
    CHECK(analog_test::allFinite(out));
    CHECK(device.getStageResetCount() == 0u);
    return out;
}

Buffer renderKnob(std::string_view id, double value, const Buffer &input,
                  const June16thConfig &config = {}) {
    June16th device(config);
    REQUIRE(device.setParameter(id, value));
    device.prepare(kRate, 512, static_cast<int>(input.size()));
    return renderPrepared(device, input);
}

// Without Mono Input, for inputs whose sides must stay apart.
Buffer renderStereo(double mode, const Buffer &input, const June16thConfig &config = {}) {
    return renderMode(mode, input, config, 0.0);
}

double rms(const Channel &x, std::size_t from, std::size_t to) {
    double sum = 0.0;
    for (std::size_t i = from; i < to; ++i)
        sum += double{x[i]} * double{x[i]};
    return std::sqrt(sum / static_cast<double>(to - from));
}

} // namespace

// spec section 3 "Parameters", D-373 for Mix and Noise.
TEST_CASE("june-16th api: parameter table equals the spec", "[api]") {
    STATIC_REQUIRE(parameterCount == 6);
    const auto check = [](std::size_t index, std::string_view id, double maximum, double standard) {
        INFO("parameter " << id);
        CHECK(parameterInfo[index].id == id);
        CHECK(parameterInfo[index].minimum == 0.0);
        CHECK(parameterInfo[index].maximum == maximum);
        CHECK(parameterInfo[index].defaultValue == standard);
    };
    check(analog::june_16th::chorusMode, kMode, 3.0, 1.0);
    check(analog::june_16th::mix, kMix, 100.0, 50.0);
    check(analog::june_16th::noise, kNoise, 1.0, 0.0);
    check(analog::june_16th::noiseGate, kGate, 1.0, 0.0);
    // By id: the plan does not name the enum values.
    const auto checkById = [&](std::string_view id, double maximum, double standard) {
        const auto found = std::find_if(parameterInfo.begin(), parameterInfo.end(),
                                        [id](const auto &info) { return info.id == id; });
        REQUIRE(found != parameterInfo.end());
        check(static_cast<std::size_t>(found - parameterInfo.begin()), id, maximum, standard);
    };
    checkById(kMono, 1.0, 1.0);
    checkById(kWidth, 100.0, 50.0);
}

TEST_CASE("june-16th api: a new device runs in mode I", "[api]") {
    const Buffer input = noiseInput(2);
    June16th untouched;
    untouched.prepare(kRate, 512, 2);
    CHECK(bitIdentical(renderPrepared(untouched, input), renderMode(1.0, input)));
}

TEST_CASE("june-16th api: values are rounded and clamped to the four modes", "[api]") {
    const Buffer input = noiseInput(2);
    const Buffer modes[] = {renderMode(0.0, input), renderMode(1.0, input), renderMode(2.0, input),
                            renderMode(3.0, input)};
    for (std::size_t a = 0; a < 4; ++a)
        for (std::size_t b = a + 1; b < 4; ++b) {
            INFO("modes " << a << " and " << b);
            CHECK_FALSE(bitIdentical(modes[a], modes[b]));
        }
    constexpr double kLargest = std::numeric_limits<double>::max();
    // Exact halves are left out: the plan does not say which way they go.
    const std::pair<double, std::size_t> cases[] = {
        {-kLargest, 0}, {-1.0, 0}, {0.4, 0}, {0.6, 1}, {1.4, 1},
        {1.6, 2},       {2.4, 2},  {2.6, 3}, {4.0, 3}, {kLargest, 3}};
    for (const auto &[value, expected] : cases) {
        INFO("value " << value);
        CHECK(bitIdentical(renderMode(value, input), modes[expected]));
    }
}

TEST_CASE("june-16th api: Mix is clamped, Noise is rounded and clamped", "[api]") {
    const Buffer input = noiseInput(2);
    const Buffer standard = renderMode(1.0, input);
    CHECK(bitIdentical(renderKnob(kMix, 50.0, input), standard));
    CHECK(bitIdentical(renderKnob(kNoise, 0.0, input), standard));
    const Buffer dry = renderKnob(kMix, 0.0, input), full = renderKnob(kMix, 100.0, input);
    const Buffer noisy = renderKnob(kNoise, 1.0, input);
    CHECK_FALSE(bitIdentical(dry, full));
    CHECK_FALSE(bitIdentical(noisy, standard));
    // No steps between whole values.
    CHECK_FALSE(bitIdentical(renderKnob(kMix, 50.3, input), standard));
    for (const double low : {-1.0, -1.0e9})
        CHECK(bitIdentical(renderKnob(kMix, low, input), dry));
    for (const double high : {100.1, 1.0e9})
        CHECK(bitIdentical(renderKnob(kMix, high, input), full));
    for (const double off : {-1.0e9, -1.0, 0.4})
        CHECK(bitIdentical(renderKnob(kNoise, off, input), standard));
    for (const double on : {0.6, 2.0, 1.0e9})
        CHECK(bitIdentical(renderKnob(kNoise, on, input), noisy));
}

// Heard through the noise: a gate that starts closed under this quiet input lets none through.
TEST_CASE("june-16th api: Noise Gate is rounded and clamped", "[api]") {
    const Buffer quiet(2, analog_test::silence(4800));
    const auto isClosed = [&](double value) {
        June16th device;
        REQUIRE(device.setParameter(kNoise, 1.0));
        REQUIRE(device.setParameter(kGate, value));
        device.prepare(kRate, 512, 2);
        return analog_test::maxAbs(renderPrepared(device, quiet)) == 0.0;
    };
    for (const double off : {-1.0e9, -1.0, 0.0, 0.4})
        CHECK_FALSE(isClosed(off));
    for (const double on : {0.6, 1.0, 2.0, 1.0e9})
        CHECK(isClosed(on));
}

TEST_CASE("june-16th api: NaN and unknown ids are refused and change nothing", "[api]") {
    const Buffer input = noiseInput(2);
    June16th device;
    REQUIRE(device.setParameter(kMode, 2.0));
    device.prepare(kRate, 512, 2);
    for (const std::string_view id : {kMode, kMix, kNoise, kGate, kMono, kWidth})
        CHECK_FALSE(device.setParameter(id, kNan));
    for (const std::string_view id :
         {"", "x_bypass", "x_mix", "chorus_mode ", "CHORUS_MODE", "chorus", "Mix", "mix ", "gate",
          "mono", "Width", "stereo_width", "x_trim_out", "wetOnly", "lfoHold", "unknown.id"})
        for (const double value : {0.0, 1.0, -1.0e9, 1.0e9, kNan}) {
            INFO("id '" << id << "', value " << value);
            CHECK_FALSE(device.setParameter(id, value));
        }
    CHECK(bitIdentical(renderPrepared(device, input), renderMode(2.0, input)));
}

// Plan contract: after reset() the fade stands at its end value.
TEST_CASE("june-16th api: reset() goes straight to the latest mode", "[api]") {
    const Buffer input = noiseInput(2);
    for (const double before : {0.0, 1.0, 2.0, 3.0})
        for (const double after : {0.0, 1.0, 2.0, 3.0}) {
            INFO("mode " << before << " to " << after);
            June16th device;
            REQUIRE(device.setParameter(kMode, before));
            device.prepare(kRate, 512, 2);
            renderPrepared(device, input);
            REQUIRE(device.setParameter(kMode, after));
            device.reset();
            CHECK(bitIdentical(renderPrepared(device, input), renderMode(after, input)));
        }

    // The held middle delay is about 3.5 ms: a fade still running would show at 8 to 13 ms.
    June16thConfig config;
    config.wetOnly = true;
    config.lfoHold = 0.0;
    const Channel tone = analog_test::sine(kRate, 24000, 1000.0, 0.1);
    const Buffer wet = renderMode(1.0, {tone, tone}, config);
    for (const Channel &side : wet) {
        const double early = gainToDb(rms(side, 384, 624) / rms(side, 14400, 24000));
        INFO("wet level at 8 to 13 ms against later: " << early << " dB");
        CHECK(std::abs(early) <= 0.5);
    }
}

// spec section 3 "Code-level settings", ranges as in the plan contract.
TEST_CASE("june-16th api: configuration limits", "[api]") {
    CHECK(isValid(June16thConfig{}));
    CHECK_NOTHROW(June16th{});
    const auto check = [](auto change, double value, bool valid) {
        June16thConfig config;
        change(config, value);
        INFO("value " << value);
        CHECK(isValid(config) == valid);
        if (valid)
            CHECK_NOTHROW(June16th(config));
        else
            CHECK_THROWS_AS(June16th(config), std::invalid_argument);
    };
    const auto checkRange = [&](const char *name, auto change, double minimum, double maximum) {
        INFO(name);
        for (const double value : {minimum, 0.5 * (minimum + maximum), maximum})
            check(change, value, true);
        const double beyond = 0.001 * (maximum - minimum);
        for (const double value : {minimum - beyond, maximum + beyond, kNan, kInfinity, -kInfinity})
            check(change, value, false);
    };
    checkRange("lfoStartPhase", [](auto &c, double v) { c.lfoStartPhase = v; }, 0.0, 1.0);
    checkRange("lfoHold", [](auto &c, double v) { c.lfoHold = v; }, -1.0, 1.0);
    checkRange("chipGainDb", [](auto &c, double v) { c.chipGainDb = v; }, -4.0, 4.0);
}

TEST_CASE("june-16th api: every configuration setting reaches the sound", "[api]") {
    const Buffer input = noiseInput(2);
    const Buffer standard = renderMode(1.0, input);
    const auto differs = [&](const char *name, auto change) {
        INFO(name);
        June16thConfig config;
        change(config);
        CHECK_FALSE(bitIdentical(standard, renderMode(1.0, input, config)));
    };
    differs("revision", [](auto &c) { c.revision = Revision::v2; });
    June16thConfig sum;
    sum.sumInputToMono = true;
    CHECK_FALSE(bitIdentical(renderStereo(1.0, input), renderStereo(1.0, input, sum)));
    differs("wetOnly", [](auto &c) { c.wetOnly = true; });
    differs("lfoStartPhase", [](auto &c) { c.lfoStartPhase = 0.3; });
    differs("lfoHold", [](auto &c) { c.lfoHold = 0.0; });
    differs("chipGainDb", [](auto &c) { c.chipGainDb = 0.0; });
}

// D-373: the copy alone at gain 1, without the Mix gains.
TEST_CASE("june-16th api: wetOnly is the copy without the Mix gains", "[api]") {
    const Buffer input = noiseInput(2);
    June16thConfig wetOnly;
    wetOnly.wetOnly = true;
    CHECK(analog_test::maxAbs(renderMode(0.0, input, wetOnly)) == 0.0);
    for (const double mix : {0.0, 25.0, 100.0})
        CHECK(bitIdentical(renderKnob(kMix, mix, input, wetOnly), renderMode(1.0, input, wetOnly)));
    for (const bool sum : {false, true})
        for (const double mode : {1.0, 2.0, 3.0}) {
            INFO("mode " << mode << ", sumInputToMono " << sum);
            June16thConfig full;
            full.sumInputToMono = wetOnly.sumInputToMono = sum;
            const Buffer wet = renderStereo(mode, input, wetOnly);
            const Buffer out = renderStereo(mode, input, full);
            for (std::size_t c = 0; c < 2; ++c) {
                const june::MixFit fit = june::fitMix(input[c], wet[c], out[c]);
                CHECK(june::leftOver(fit, input[c], wet[c], out[c]) <= dbToGain(-120.0));
                CHECK(std::abs(fit.dry - june::mixAt(june::kDefaultMix).dry) <= 1e-5);
            }
        }
}

// spec section 3 "Stereo" and section 7 row 2.4; plan contract, "One channel: the left line only".
TEST_CASE("june-16th api: one and two channels", "[api]") {
    const Buffer input = noiseInput(2);
    const Channel quiet = analog_test::silence(input[0].size());
    June16thConfig sum;
    sum.sumInputToMono = true;
    for (const double mode : {1.0, 2.0, 3.0}) {
        INFO("mode " << mode);
        const Buffer stereo = renderStereo(mode, input);
        CHECK(bitIdentical(renderStereo(mode, {input[0]}), {stereo[0]}));
        June16th device;
        REQUIRE(device.setParameter(kMode, mode));
        REQUIRE(device.setParameter(kMono, 0.0));
        device.prepare(kRate, 512, 2);
        CHECK(bitIdentical(renderPrepared(device, {input[0]}), {stereo[0]}));

        const Buffer leftOnly = renderStereo(mode, {input[0], quiet});
        CHECK(bitIdentical({leftOnly[0]}, {stereo[0]}));
        CHECK(analog_test::maxAbs({leftOnly[1]}) <= dbToGain(-120.0));
        const Buffer rightOnly = renderStereo(mode, {quiet, input[1]});
        CHECK(bitIdentical({rightOnly[1]}, {stereo[1]}));
        CHECK(analog_test::maxAbs({rightOnly[0]}) <= dbToGain(-120.0));

        const Buffer same = renderStereo(mode, {input[0], input[0]});
        CHECK_FALSE(bitIdentical({same[0]}, {same[1]}));
        CHECK(bitIdentical(renderStereo(mode, {input[0], input[0]}, sum), same));
        CHECK(analog_test::maxAbs({renderStereo(mode, {input[0], quiet}, sum)[1]}) >
              dbToGain(-40.0));
    }
}

// The dry path is direct and the line is still empty, so the first sample is the input times the
// dry gain of D-373 at the default Mix.
TEST_CASE("june-16th api: latency is 0 and an impulse leaves at once", "[api]") {
    for (const double rate : analog_test::kSampleRates)
        for (const double mode : {0.0, 1.0, 2.0, 3.0}) {
            INFO("rate " << rate << ", mode " << mode);
            June16th device;
            REQUIRE(device.setParameter(kMode, mode));
            device.prepare(rate, 512, 2);
            CHECK(device.getLatencySamples() == 0);
            CHECK(device.getFilterDelaySamples() == 0.0);
            Buffer input(2, analog_test::silence(512));
            input[0][0] = input[1][0] = 0.5f;
            const Buffer out = analog_test::render(device, input, {512});
            const double expected = mode == 0.0 ? 0.5 : 0.5 * june::mixAt(june::kDefaultMix).dry;
            for (const Channel &side : out)
                CHECK(std::abs(side[0] - expected) <= (mode == 0.0 ? 0.0 : dbToGain(-120.0)));
        }
}

// Plan A-T06: the tail covers -120 dBFS after +12 dBFS.
// The tone stops once at a zero crossing and once at a peak.
TEST_CASE("june-16th api: the reported tail covers the measured decay", "[tail]") {
    for (const double mode : {1.0, 2.0, 3.0})
        for (const double rate : {44100.0, 48000.0, 192000.0})
            for (const double hertz : {20.0, 200.0})
                for (const double stopPhase : {0.0, 0.5 * std::numbers::pi}) {
                    June16th device;
                    REQUIRE(device.setParameter(kMode, mode));
                    device.prepare(rate, 512, 2);
                    const int tail = device.getTailSamples();
                    REQUIRE(tail > 0);
                    CHECK(device.getSettleSamples() == tail);
                    const std::size_t toneLength = samplesFor(rate, 1.0);
                    const std::size_t quiet =
                        static_cast<std::size_t>(tail) + samplesFor(rate, 1.0);
                    const Channel signal = analog_test::concat(
                        {analog_test::sine(rate, toneLength, hertz, dbToGain(12.0), stopPhase),
                         analog_test::silence(quiet)});
                    const Buffer out = renderPrepared(device, {signal, signal});
                    std::size_t decay = 0;
                    for (const Channel &side : out)
                        for (std::size_t i = toneLength; i < side.size(); ++i)
                            if (std::abs(double{side[i]}) > dbToGain(-120.0))
                                decay = std::max(decay, i + 1 - toneLength);
                    INFO("mode " << mode << ", rate " << rate << ", " << hertz << " Hz, stop phase "
                                 << stopPhase << ": decay " << static_cast<double>(decay) / rate
                                 << " s, tail " << tail / rate << " s");
                    CHECK(decay > 0u);
                    CHECK(decay <= static_cast<std::size_t>(tail));
                    if (hertz == 20.0 && rate == 48000.0)
                        std::cout << "tail, mode " << mode << ": measured "
                                  << static_cast<double>(decay) / rate << " s, reported "
                                  << tail / rate << " s\n";
                }
}

// DeviceProcessor.h, getSettleSamples(): a reset instance comes within -120 dB of one that has been
// running on the same input.
// The LFO is held where the clock period is a simple fraction of samples and the reset comes after
// a whole number of such groups: both instances then tick at the same moments.
TEST_CASE("june-16th api: a reset instance settles within getSettleSamples()", "[tail]") {
    using analog::june_16th::Mode;
    using analog::june_16th::Side;
    struct Case {
        double rate;
        Mode mode;
        int samples, ticks;
    };
    const Case cases[] = {{44100.0, Mode::one, 1, 1},
                          {48000.0, Mode::two, 1, 1},
                          {48000.0, Mode::oneAndTwo, 5, 4},
                          {192000.0, Mode::one, 4, 1},
                          {192000.0, Mode::oneAndTwo, 5, 1}};
    double worstDb = -1000.0;
    for (const Case &c : cases)
        for (const Side side : {Side::left, Side::right}) {
            // The time fix of the input correction, in samples per clock period (step 9, round 1).
            constexpr double kTimeFix = 0.222084 / 128.5;
            const auto period = [&](double lfo) {
                return c.rate * chipPeriodSeconds(side, c.mode, Revision::v1, lfo) + kTimeFix;
            };
            const double wanted = static_cast<double>(c.samples) / c.ticks;
            June16thConfig config;
            config.revision = Revision::v1;
            config.wetOnly = true;
            config.lfoHold = 2.0 * (wanted - period(-1.0)) / (period(1.0) - period(-1.0)) - 1.0;
            REQUIRE(isValid(config));

            June16th running(config);
            June16th restarted(config);
            for (June16th *device : {&running, &restarted}) {
                REQUIRE(device->setParameter(kMode, static_cast<double>(c.mode)));
                device->prepare(c.rate, 512, 2);
            }
            const auto settle = static_cast<std::size_t>(running.getSettleSamples());
            const std::size_t group = static_cast<std::size_t>(c.samples);
            const std::size_t start = samplesFor(c.rate, 1.0) / group * group;
            const std::size_t length = start + settle + samplesFor(c.rate, 0.5);
            analog_test::Rng rng(0x5E771E);
            // Half 20 Hz, which fills the slowest filters, and half noise: -12 dBFS together.
            const Channel signal =
                analog_test::added(analog_test::sine(c.rate, length, 20.0, 0.5 * dbToGain(-12.0)),
                                   analog_test::whiteNoise(rng, length, 0.5 * dbToGain(-12.0)));
            const Channel rest(signal.begin() + static_cast<std::ptrdiff_t>(start), signal.end());
            const std::size_t channel = side == Side::left ? 0 : 1;
            const Channel all = renderPrepared(running, {signal, signal})[channel];
            const Channel expected(all.begin() + static_cast<std::ptrdiff_t>(start), all.end());
            const Channel out = renderPrepared(restarted, {rest, rest})[channel];
            const double peak = analog_test::maxAbs({expected}, settle);
            REQUIRE(peak > 0.0);
            REQUIRE(analog_test::maxAbsDifference({out}, {expected}) > 0.01 * peak);
            const double level =
                gainToDb(analog_test::maxAbsDifference({out}, {expected}, settle) / peak);
            INFO("rate " << c.rate << ", mode " << static_cast<int>(c.mode) << ", side " << channel
                         << ": " << level << " dB after " << settle << " samples");
            CHECK(level <= -120.0);
            worstDb = std::max(worstDb, level);
        }
    std::cout << "reset instance after the settle time: " << worstDb << " dB\n";
}
