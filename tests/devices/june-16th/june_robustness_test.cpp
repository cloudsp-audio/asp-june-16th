// Plan june-16th-A-T03: robustness checks and the Off setting.
//
// Off runs through the shared harness. The active modes cannot: the harness also asks that a
// time-shifted input gives a time-shifted output, and a free-running LFO must not do that. They get
// every other harness check here, with the harness's own signals and limits.
// Not applicable: channel symmetry (spec P2, the two lines differ), gain reduction, attack,
// release.
#include "common/DeviceHarness.h"
#include "devices/june-16th/June16th.h"
#include "devices/june-16th/June16thConfig.h"
#include "devices/june-16th/JuneMotion.h"

#include <catch2/catch_get_random_seed.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <type_traits>
#include <utility>
#include <vector>

using analog::june_16th::June16th;
using analog::june_16th::June16thConfig;
using analog_test::bitIdentical;
using analog_test::Buffer;
using analog_test::Channel;
using analog_test::dbToGain;
using analog_test::fixedSchedule;
using analog_test::lengthOf;
using analog_test::makePrepared;
using analog_test::samplesFor;

static_assert(std::is_base_of_v<analog::DeviceProcessor, June16th>);
static_assert(std::is_final_v<June16th>);
static_assert(std::is_default_constructible_v<June16th>);
static_assert(!std::is_convertible_v<June16thConfig, June16th>, "constructor must be explicit");

namespace {

constexpr double kActiveModes[] = {1.0, 2.0, 3.0};
constexpr double kAllModes[] = {0.0, 1.0, 2.0, 3.0};
// Test standard, "Optimization null tolerance" and "DC".
const double kNull = dbToGain(-120.0);
const double kMaxDcOffset = dbToGain(-90.0);

std::uint64_t testSeed() { return 0x16C40000ull ^ Catch::getSeed(); }

analog_test::DeviceUnderTest deviceUnderTest(double mode) {
    analog_test::DeviceUnderTest dut;
    dut.make = [mode] {
        auto device = std::make_unique<June16th>();
        REQUIRE(device->setParameter("chorus_mode", mode));
        return device;
    };
    dut.numChannels = 2;
    dut.channelsSymmetric = false;
    // Plan stage A, "Sum and switching": in Off the output is the input sample itself.
    dut.passesInputThrough = mode == 0.0;
    return dut;
}

Buffer renderFresh(double mode, double rate, const Buffer &input,
                   const analog_test::BlockSchedule &schedule) {
    const auto device = makePrepared(deviceUnderTest(mode), rate, static_cast<int>(input.size()));
    return analog_test::render(*device, input, schedule);
}

Buffer renderFresh(double mode, double rate, const Buffer &input) {
    return renderFresh(mode, rate, input, fixedSchedule(lengthOf(input), 64));
}

Buffer inStereo(const Channel &channel) { return {channel, channel}; }

Buffer joined(const Buffer &a, const Buffer &b) {
    return {analog_test::concat({a[0], b[0]}), analog_test::concat({a[1], b[1]})};
}

std::size_t tailOf(const analog::DeviceProcessor &device) {
    REQUIRE(device.getTailSamples() > 0);
    return static_cast<std::size_t>(device.getTailSamples());
}

template <typename Check> void forEveryActiveModeAndRate(Check check) {
    INFO("seed " << testSeed());
    for (const double mode : kActiveModes)
        for (const double rate : analog_test::kSampleRates) {
            INFO("mode " << mode << ", rate " << rate);
            check(mode, rate);
        }
}

} // namespace

TEST_CASE("device_robustness: june-16th, Off", "[harness_off]") {
    analog_test::runDeviceRobustness(deviceUnderTest(0.0));
}

TEST_CASE("device_robustness: june-16th, block sizes and no allocation", "[active]") {
    forEveryActiveModeAndRate([](double mode, double rate) {
        const Buffer input = analog_test::programSignal(rate, 2, testSeed());
        const std::size_t length = lengthOf(input);
        const auto dut = deviceUnderTest(mode);
        std::vector<analog_test::BlockSchedule> schedules;
        for (const int size : {1, 7, 64, 512, dut.maxBlockSize})
            schedules.push_back(fixedSchedule(length, size));
        // Holds empty blocks too.
        schedules.push_back(analog_test::randomSchedule(length, dut.maxBlockSize, testSeed()));
        Buffer reference;
        for (std::size_t i = 0; i < schedules.size(); ++i) {
            INFO("schedule " << i << ", first block " << schedules[i].front());
            const auto device = makePrepared(dut, rate, 2);
            analog_test::BlockRenderer renderer(*device, input);
            renderer.run(schedules[i]);
            CHECK(renderer.allocationEvents() == 0u);
            CHECK(device->getStageResetCount() == 0u);
            CHECK(analog_test::allFinite(renderer.output()));
            CHECK_FALSE(analog_test::anySubnormal(renderer.output()));
            if (i == 0)
                reference = renderer.output();
            INFO(analog_test::describeDifference(reference, renderer.output()));
            CHECK(bitIdentical(reference, renderer.output()));
        }
    });
}

// D-373: Mix and Noise move with the mode, at odd moments and at the edges of the ranges.
TEST_CASE("device_robustness: june-16th, block sizes while Mix and Noise move", "[active]") {
    for (const double rate : analog_test::kSampleRates) {
        INFO("rate " << rate << ", seed " << testSeed());
        const Buffer input = analog_test::programSignal(rate, 2, testSeed() + 3);
        analog_test::Rng rng(testSeed() ^ 0x313);
        std::vector<june::Event> events;
        for (std::size_t at = 101; at < lengthOf(input);
             at += static_cast<std::size_t>(rng.uniformInt(1, 1500))) {
            const int kind = rng.uniformInt(0, 5);
            if (kind == 0)
                events.emplace_back(at, rng.uniformInt(0, 3));
            else if (kind == 1)
                events.emplace_back(at, "noise", rng.uniformInt(0, 1));
            else
                events.emplace_back(at, "mix", 12.5 * rng.uniformInt(0, 8));
        }
        const Buffer reference = june::renderMoving(1, events, input, rate, {}, 1);
        REQUIRE_FALSE(bitIdentical(reference, june::renderMoving(1, {}, input, rate, {}, 1)));
        for (const int blockSize : {7, 64, 512, june::kMaxBlock}) {
            const Buffer out = june::renderMoving(1, events, input, rate, {}, blockSize);
            INFO("block size " << blockSize << ": "
                               << analog_test::describeDifference(reference, out));
            CHECK(bitIdentical(reference, out));
        }
    }
}

// The Noise Gate On, moved together with everything else. Quiet stretches let it close.
TEST_CASE("device_robustness: june-16th, block sizes and reset with the Noise Gate", "[gate]") {
    for (const double rate : analog_test::kSampleRates) {
        INFO("rate " << rate << ", seed " << testSeed());
        const Buffer program = analog_test::programSignal(rate, 2, testSeed() + 4);
        const Buffer quiet = inStereo(analog_test::silence(samplesFor(rate, 0.6)));
        const Buffer input = joined(joined(quiet, program), joined(quiet, program));
        analog_test::Rng rng(testSeed() ^ 0x6A7E);
        std::vector<june::Event> events;
        for (std::size_t at = 101; at < lengthOf(input);
             at += static_cast<std::size_t>(rng.uniformInt(1, static_cast<int>(0.2 * rate)))) {
            const int kind = rng.uniformInt(0, 5);
            if (kind == 0)
                events.emplace_back(at, rng.uniformInt(0, 3));
            else if (kind == 1)
                events.emplace_back(at, "noise", rng.uniformInt(0, 1));
            else if (kind == 2)
                events.emplace_back(at, "mix", 12.5 * rng.uniformInt(0, 8));
            else
                events.emplace_back(at, "noise_gate", rng.uniformInt(0, 1));
        }
        const june::Start gated{1, june::kDefaultMix, 1.0, 1.0};
        for (const auto &moves : {std::vector<june::Event>{}, events}) {
            const Buffer reference = june::renderMoving(gated, moves, input, rate, {}, 1);
            for (const int blockSize : {7, 64, 512, june::kMaxBlock}) {
                const Buffer out = june::renderMoving(gated, moves, input, rate, {}, blockSize);
                INFO(moves.size() << " moves, block size " << blockSize << ": "
                                  << analog_test::describeDifference(reference, out));
                CHECK(bitIdentical(reference, out));
            }
        }

        auto dut = deviceUnderTest(1.0);
        dut.make = [] {
            auto device = std::make_unique<June16th>();
            REQUIRE(device->setParameter("noise", 1.0));
            REQUIRE(device->setParameter("noise_gate", 1.0));
            return device;
        };
        const auto schedule = fixedSchedule(lengthOf(input), 64);
        const Buffer fresh = analog_test::render(*makePrepared(dut, rate, 2), input, schedule);
        // Left open by the program, with the hold running.
        const auto device = makePrepared(dut, rate, 2);
        analog_test::render(*device, program, fixedSchedule(lengthOf(program), 64));
        device->reset();
        CHECK(bitIdentical(fresh, analog_test::render(*device, input, schedule)));
    }
}

// "Fresh" includes the LFO phase: the time before reset() is no whole number of LFO cycles.
TEST_CASE("device_robustness: june-16th, determinism, reset and instances", "[active]") {
    forEveryActiveModeAndRate([](double mode, double rate) {
        const Buffer input = analog_test::programSignal(rate, 2, testSeed() + 1);
        const Buffer fresh = renderFresh(mode, rate, input);
        CHECK(bitIdentical(fresh, renderFresh(mode, rate, input)));

        const auto device = makePrepared(deviceUnderTest(mode), rate, 2);
        const Buffer loud = inStereo(
            analog_test::logSweep(rate, samplesFor(rate, 0.3), 20.0, 20000.0, dbToGain(12.0)));
        analog_test::render(*device, loud, fixedSchedule(lengthOf(loud), 64));
        device->reset();
        const auto schedule = fixedSchedule(lengthOf(input), 64);
        const Buffer afterReset = analog_test::render(*device, input, schedule);
        INFO("after reset: " << analog_test::describeDifference(fresh, afterReset));
        CHECK(bitIdentical(fresh, afterReset));

        const double otherRate = rate == 44100.0 ? 192000.0 : 44100.0;
        const auto moved = makePrepared(deviceUnderTest(mode), otherRate, 2);
        analog_test::render(*moved, loud, fixedSchedule(lengthOf(loud), 64));
        moved->prepare(rate, 2048, 2);
        CHECK(bitIdentical(fresh, analog_test::render(*moved, input, schedule)));

        const Buffer otherInput = analog_test::programSignal(rate, 2, testSeed() + 2);
        const auto first = makePrepared(deviceUnderTest(mode), rate, 2);
        const auto second = makePrepared(deviceUnderTest(mode), rate, 2);
        analog_test::BlockRenderer firstRun(*first, input);
        analog_test::BlockRenderer secondRun(*second, otherInput);
        while (!firstRun.finished() || !secondRun.finished()) {
            firstRun.step(64);
            secondRun.step(64);
        }
        CHECK(bitIdentical(fresh, firstRun.output()));
        CHECK(bitIdentical(renderFresh(mode, rate, otherInput), secondRun.output()));
    });
}

// Plan A-T06: the tail reaches -120 dBFS after +12 dBFS, so that is the limit after the tail.
TEST_CASE("device_robustness: june-16th, silence and subnormal input", "[active]") {
    forEveryActiveModeAndRate([](double mode, double rate) {
        const std::size_t second = samplesFor(rate, 1.0);
        const auto device = makePrepared(deviceUnderTest(mode), rate, 2);
        const std::size_t tail = tailOf(*device);
        const Buffer zeros = inStereo(analog_test::silence(second));
        CHECK(analog_test::maxAbs(renderFresh(mode, rate, zeros)) == 0.0);

        const Buffer program = analog_test::programSignal(rate, 2, testSeed());
        const Buffer input = joined(program, inStereo(analog_test::silence(tail + second)));
        const Buffer out = analog_test::render(*device, input, fixedSchedule(lengthOf(input), 64));
        const double left = analog_test::maxAbs(out, lengthOf(program) + tail);
        INFO("after the tail " << analog_test::gainToDb(left) << " dBFS");
        CHECK(left <= kNull);
        CHECK_FALSE(analog_test::anySubnormal(out));
        device->reset();
        CHECK(analog_test::maxAbs(analog_test::render(*device, zeros, fixedSchedule(second, 64))) ==
              0.0);

        analog_test::Rng rng(testSeed() ^ 0x5B5B);
        const Buffer tiny{analog_test::subnormals(rng, samplesFor(rate, 0.25)),
                          analog_test::subnormals(rng, samplesFor(rate, 0.25))};
        const Buffer tinyOut = renderFresh(mode, rate, tiny);
        CHECK(analog_test::allFinite(tinyOut));
        CHECK_FALSE(analog_test::anySubnormal(tinyOut));
    });
}

// The outputs of a signal and of its inverse are averaged: the slow part of the noise and the
// cut-off end of the delayed copy cancel, real DC does not (as in the harness's inverse-pair
// check).
TEST_CASE("device_robustness: june-16th, no added DC", "[active]") {
    forEveryActiveModeAndRate([](double mode, double rate) {
        const std::size_t settle = tailOf(*makePrepared(deviceUnderTest(mode), rate, 2));
        const std::size_t length = settle + samplesFor(rate, 2.0);
        analog_test::Rng rng(testSeed() ^ 0xDC);
        Buffer input;
        Buffer inverse;
        for (int c = 0; c < 2; ++c) {
            input.push_back(
                analog_test::added(analog_test::sine(rate, length, 997.0, dbToGain(-6.0)),
                                   analog_test::whiteNoise(rng, length, dbToGain(-20.0))));
            inverse.push_back(analog_test::scaled(input.back(), -1.0));
        }
        const Buffer out = renderFresh(mode, rate, input);
        const Buffer inverseOut = renderFresh(mode, rate, inverse);
        for (std::size_t c = 0; c < 2; ++c) {
            double sum = 0.0;
            for (std::size_t i = settle; i < length; ++i)
                sum += 0.5 * (double{out[c][i]} + double{inverseOut[c][i]});
            const double dc = std::abs(sum / static_cast<double>(length - settle));
            INFO("channel " << c << ": " << analog_test::gainToDb(dc) << " dBFS");
            CHECK(dc <= kMaxDcOffset);
        }
    });
}

TEST_CASE("device_robustness: june-16th, extreme input stays finite and recovers", "[active]") {
    forEveryActiveModeAndRate([](double mode, double rate) {
        const std::size_t length = samplesFor(rate, 0.5);
        const double plus12 = dbToGain(12.0);
        const std::pair<const char *, Channel> signals[] = {
            {"+12 dBFS sine", analog_test::sine(rate, length, 1000.0, plus12)},
            {"+12 dBFS sweep", analog_test::logSweep(rate, length, 20.0, 20000.0, plus12)},
            {"0 dBFS square", analog_test::square(rate, length, 100.0, 1.0)},
            {"+12 dBFS square", analog_test::square(rate, length, 100.0, plus12)},
            {"0 dBFS impulses", analog_test::impulses(length, 4801, 1.0)},
            {"+12 dBFS impulses", analog_test::impulses(length, 4801, plus12)},
        };
        const Buffer program = analog_test::programSignal(rate, 2, testSeed());
        const std::size_t tail = tailOf(*makePrepared(deviceUnderTest(mode), rate, 2));
        const std::size_t settle = length + tail;
        const Buffer unstressed =
            renderFresh(mode, rate, joined(inStereo(analog_test::silence(settle)), program));
        for (const auto &[name, signal] : signals) {
            INFO(name);
            const Buffer input = joined(
                inStereo(analog_test::concat({signal, analog_test::silence(tail)})), program);
            const auto device = makePrepared(deviceUnderTest(mode), rate, 2);
            const Buffer out =
                analog_test::render(*device, input, fixedSchedule(lengthOf(input), 64));
            CHECK(analog_test::allFinite(out));
            CHECK(device->getStageResetCount() == 0u);
            const double difference = analog_test::maxAbsDifference(out, unstressed, settle);
            INFO("difference after recovery " << analog_test::gainToDb(difference) << " dBFS");
            CHECK(difference <= kNull);
        }
    });
}

// Plan A-T06: "Invalid input becomes 0".
TEST_CASE("device_robustness: june-16th, NaN and infinite input count as zero", "[input_checks]") {
    constexpr float kInfinity = std::numeric_limits<float>::infinity();
    constexpr float kInvalid[] = {std::numeric_limits<float>::quiet_NaN(), kInfinity, -kInfinity};
    for (const double mode : kAllModes)
        for (const double rate : {44100.0, 48000.0, 192000.0}) {
            INFO("mode " << mode << ", rate " << rate);
            const Buffer clean = analog_test::programSignal(rate, 2, 0xBAD1);
            Buffer invalid = clean;
            Buffer zeroed = clean;
            const std::size_t from = clean[0].size() / 3;
            // Only the left channel is hit.
            for (std::size_t i = 0; i < 300; ++i) {
                invalid[0][from + i] = kInvalid[i % 3];
                zeroed[0][from + i] = 0.0f;
            }
            const Buffer out = renderFresh(mode, rate, invalid);
            const Buffer expected = renderFresh(mode, rate, zeroed);
            CHECK(analog_test::allFinite(out));
            INFO(analog_test::describeDifference(expected, out));
            CHECK(bitIdentical(expected, out));
            // Without Mono Input the right side must not notice.
            const june::Start stereo{static_cast<int>(mode), june::kDefaultMix, 0.0, 0.0, 0.0};
            CHECK(bitIdentical({june::renderMoving(stereo, {}, clean, rate, {})[1]},
                               {june::renderMoving(stereo, {}, invalid, rate, {})[1]}));
        }
}

// Plan stage A, "Sum and switching"; spec section 7 (a), "Level change and neutral behavior".
// D-373 took the mixer's ceiling away, so it holds up to +12 dBFS (was 0 dBFS).
TEST_CASE("june-16th off: the output is the input, bit for bit", "[off]") {
    for (const double rate : analog_test::kSampleRates) {
        const std::size_t length = samplesFor(rate, 0.5);
        const double plus12 = dbToGain(12.0);
        analog_test::Rng rng(0x0FF);
        const std::pair<const char *, Buffer> signals[] = {
            {"program", analog_test::programSignal(rate, 2, 0x0FF)},
            {"+12 dBFS noise",
             {analog_test::whiteNoise(rng, length, plus12),
              analog_test::whiteNoise(rng, length, plus12)}},
            {"+12 dBFS sweep",
             inStereo(analog_test::logSweep(rate, length, 20.0, 20000.0, plus12))},
            {"+12 dBFS square", inStereo(analog_test::square(rate, length, 100.0, plus12))},
            {"+12 dBFS impulses", inStereo(analog_test::impulses(length, 997, plus12))},
            {"-140 dBFS noise",
             {analog_test::whiteNoise(rng, length, 1.0e-7),
              analog_test::whiteNoise(rng, length, 1.0e-7)}},
        };
        for (const auto &[name, input] : signals) {
            INFO("rate " << rate << ", " << name);
            const Buffer out = renderFresh(0.0, rate, input);
            INFO(analog_test::describeDifference(input, out));
            CHECK(bitIdentical(input, out));
            CHECK(bitIdentical({input[0]}, renderFresh(0.0, rate, {input[0]})));
        }
    }
}
