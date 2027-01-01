// Mono Input: (L + R) / 2 on both sides in front of everything, as the first plugin at Mix 0 %.
// Width: the side signal of the output times width / 50, the middle unchanged. Off is the untouched
// input whatever both controls say. Limits: test standard, null tolerance, and those of the Mix
// knob for clicks.
#include "devices/june-16th/JuneMotion.h"

#include <algorithm>
#include <string>
#include <vector>

namespace {

using analog_test::bitIdentical;
using analog_test::Buffer;
using analog_test::Channel;
using analog_test::dbToGain;
using analog_test::gainToDb;
using analog_test::samplesFor;
using june::Event;
using june::renderMoving;
using june::Start;

constexpr double kRate = 48000.0;
constexpr double kClickLimitDb = -62.0;
const double kNull = dbToGain(-120.0);

Start start(int mode, double mix, double mono, double width = 50.0, double noise = 0.0) {
    return {mode, mix, noise, 0.0, mono, width};
}

Buffer render(const Start &controls, const Buffer &input, double rate = kRate) {
    return renderMoving(controls, {}, input, rate, {});
}

// Two unrelated sides.
Buffer stereoNoise(double rate = kRate, double seconds = 0.5) {
    analog_test::Rng rng(0x57E2E0);
    const std::size_t length = samplesFor(rate, seconds);
    return {analog_test::whiteNoise(rng, length, 0.1), analog_test::whiteNoise(rng, length, 0.1)};
}

Channel meanOf(const Buffer &x) {
    Channel mean;
    for (std::size_t n = 0; n < x[0].size(); ++n)
        mean.push_back(static_cast<float>(0.5 * (double{x[0][n]} + double{x[1][n]})));
    return mean;
}

Channel sideOf(const Buffer &x) {
    Channel side;
    for (std::size_t n = 0; n < x[0].size(); ++n)
        side.push_back(static_cast<float>(0.5 * (double{x[0][n]} - double{x[1][n]})));
    return side;
}

double levelDb(const Channel &x) { return june::toDb(june::rms(x, 0, x.size())); }

// 200 Hz on both sides, apart in level and phase, so that both controls have something to move.
Buffer movingTone(double seconds) {
    const std::size_t length = samplesFor(june::kClickRate, seconds);
    return {analog_test::sine(june::kClickRate, length, 200.0, dbToGain(-12.0)),
            analog_test::sine(june::kClickRate, length, 200.0, dbToGain(-18.0), 0.5 * june::kPi)};
}

} // namespace

TEST_CASE("june mono input at mix 0 % is the mean of both sides", "[mono_input]") {
    for (const double rate : analog_test::kSampleRates) {
        const Buffer input = stereoNoise(rate);
        const Channel mean = meanOf(input);
        const Channel quiet(input[0].size(), 0.0f);
        for (const int mode : {1, 2, 3}) {
            INFO("rate " << rate << ", mode " << mode);
            const Buffer out = render(start(mode, 0.0, 1.0), input, rate);
            CHECK(bitIdentical({out[0]}, {out[1]}));
            CHECK(analog_test::maxAbsDifference(out, {mean, mean}) <= kNull);
            for (const Buffer &oneSide : {Buffer{input[0], quiet}, Buffer{quiet, input[0]}})
                for (const Channel &side : render(start(mode, 0.0, 1.0), oneSide, rate))
                    june::judge("one side alone, level on each side",
                                levelDb(side) - levelDb(input[0]), june::toDb(0.5), 0.01, "dB");
            const Buffer opposite{input[0], analog_test::scaled(input[0], -1.0)};
            CHECK(analog_test::maxAbs(render(start(mode, 0.0, 1.0), opposite, rate)) <= kNull);
        }
    }
}

// The copy hears the same mean as the dry part.
TEST_CASE("june mono input comes before everything", "[mono_input]") {
    const Buffer input = stereoNoise();
    const Channel mean = meanOf(input);
    for (const int mode : {1, 2, 3})
        for (const double mix : {0.0, 50.0, 100.0})
            for (const double noise : {0.0, 1.0}) {
                INFO("mode " << mode << ", mix " << mix << ", noise " << noise);
                const Buffer mono = render(start(mode, mix, 1.0, 50.0, noise), input);
                const Buffer fromMean = render(start(mode, mix, 0.0, 50.0, noise), {mean, mean});
                CHECK(analog_test::maxAbsDifference(mono, fromMean) <= kNull);
                CHECK_FALSE(bitIdentical(mono, render(start(mode, mix, 0.0, 50.0, noise), input)));
            }
}

TEST_CASE("june mono input and width at their defaults", "[mono_input]") {
    const Buffer input = stereoNoise();
    for (const int mode : {1, 2, 3}) {
        INFO("mode " << mode);
        analog::june_16th::June16th untouched, set;
        for (auto *device : {&untouched, &set})
            REQUIRE(device->setParameter("chorus_mode", mode));
        REQUIRE(set.setParameter("mono_input", 1.0));
        REQUIRE(set.setParameter("width", 50.0));
        for (auto *device : {&untouched, &set})
            device->prepare(kRate, june::kMaxBlock, 2);
        const auto blocks = analog_test::fixedSchedule(input[0].size(), 64);
        CHECK(bitIdentical(analog_test::render(untouched, input, blocks),
                           analog_test::render(set, input, blocks)));
    }
}

TEST_CASE("june mono input and width are clamped, and reset() takes them at once", "[mono_input]") {
    const Buffer input = stereoNoise();
    const auto same = [&](const Start &a, const Start &b) {
        return bitIdentical(render(a, input), render(b, input));
    };
    for (const double off : {-1.0e9, -1.0, 0.4})
        CHECK(same(start(1, 50.0, off), start(1, 50.0, 0.0)));
    for (const double on : {0.6, 2.0, 1.0e9})
        CHECK(same(start(1, 50.0, on), start(1, 50.0, 1.0)));
    for (const double low : {-1.0e9, -1.0})
        CHECK(same(start(1, 50.0, 0.0, low), start(1, 50.0, 0.0, 0.0)));
    for (const double high : {100.1, 1.0e9})
        CHECK(same(start(1, 50.0, 0.0, high), start(1, 50.0, 0.0, 100.0)));
    // No steps between whole values.
    CHECK_FALSE(same(start(1, 50.0, 0.0, 50.3), start(1, 50.0, 0.0, 50.0)));

    analog::june_16th::June16th device;
    device.prepare(kRate, june::kMaxBlock, 2);
    const auto blocks = analog_test::fixedSchedule(input[0].size(), 64);
    analog_test::render(device, input, blocks);
    REQUIRE(device.setParameter("mono_input", 0.0));
    REQUIRE(device.setParameter("width", 80.0));
    device.reset();
    CHECK(bitIdentical(analog_test::render(device, input, blocks),
                       render(start(1, 50.0, 0.0, 80.0), input)));
}

TEST_CASE("june Off stays the input with both controls at any value", "[mono_input][width]") {
    for (const double rate : analog_test::kSampleRates) {
        const Buffer input = analog_test::programSignal(rate, 2, 0x0FF5);
        std::vector<Event> events;
        for (std::size_t at = 55; at < input[0].size(); at += 3331) {
            events.emplace_back(at, "mono_input", events.size() % 4 == 0 ? 0.0 : 1.0);
            events.emplace_back(at, "width", 25.0 * static_cast<double>(events.size() / 2 % 5));
        }
        for (const double mix : {0.0, 50.0, 100.0})
            for (const double mono : {0.0, 1.0})
                for (const double width : {0.0, 30.0, 50.0, 100.0}) {
                    INFO("rate " << rate << ", mix " << mix << ", mono " << mono << ", width "
                                 << width);
                    const Start off = start(0, mix, mono, width);
                    CHECK(bitIdentical(render(off, input, rate), input));
                    CHECK(bitIdentical(render(off, {input[0]}, rate), {input[0]}));
                }
        CHECK(bitIdentical(renderMoving(start(0, 50.0, 1.0), events, input, rate, {}), input));
    }
}

// One channel has no width, so its render is the left side without the control.
TEST_CASE("june width at 50 % changes no bit", "[width]") {
    for (const double rate : analog_test::kSampleRates) {
        const Buffer input = analog_test::programSignal(rate, 2, 0x5050);
        for (const int mode : {1, 2, 3})
            for (const double mix : {0.0, 50.0, 100.0}) {
                INFO("rate " << rate << ", mode " << mode << ", mix " << mix);
                const Buffer out = render(start(mode, mix, 0.0), input, rate);
                CHECK(bitIdentical({out[0]}, render(start(mode, mix, 0.0), {input[0]}, rate)));
                if (mix == 0.0)
                    CHECK(bitIdentical(out, input));
            }
    }
}

TEST_CASE("june width scales the side signal and nothing else", "[width]") {
    const Buffer input = stereoNoise();
    for (const int mode : {1, 2, 3})
        for (const double mix : {0.0, 50.0, 100.0})
            for (const double mono : {0.0, 1.0}) {
                INFO("mode " << mode << ", mix " << mix << ", mono " << mono);
                const Buffer natural = render(start(mode, mix, mono), input);
                const Channel middle = meanOf(natural), side = sideOf(natural);
                for (const double width : {0.0, 25.0, 75.0, 100.0}) {
                    INFO("width " << width);
                    const Buffer out = render(start(mode, mix, mono, width), input);
                    CHECK(analog_test::maxAbsDifference({meanOf(out)}, {middle}) <= kNull);
                    CHECK(analog_test::maxAbsDifference(
                              {sideOf(out)}, {analog_test::scaled(side, width / 50.0)}) <= kNull);
                    if (width == 0.0)
                        CHECK(bitIdentical({out[0]}, {out[1]}));
                    // Without a side signal there is nothing to compare.
                    if (width == 100.0 && (mix > 0.0 || mono == 0.0))
                        june::judge("side at 100 %", levelDb(sideOf(out)) - levelDb(side),
                                    june::toDb(2.0), 0.01, "dB");
                }
            }
}

TEST_CASE("june mono input and width with one channel", "[mono_input][width]") {
    const Buffer input{stereoNoise()[0]};
    for (const int mode : {1, 2, 3})
        for (const double mix : {0.0, 50.0, 100.0}) {
            INFO("mode " << mode << ", mix " << mix);
            const Buffer plain = render(start(mode, mix, 0.0), input);
            if (mix == 0.0)
                CHECK(bitIdentical(plain, input));
            for (const double mono : {0.0, 1.0})
                for (const double width : {0.0, 50.0, 100.0})
                    CHECK(bitIdentical(render(start(mode, mix, mono, width), input), plain));
        }
}

TEST_CASE("june mono input and width move without clicks", "[stereo_click]") {
    const auto taps = june::bandTaps(2000.0, 0.5 * june::kClickRate);
    const Buffer input = movingTone(1.9);
    const auto at = [](double seconds) { return samplesFor(june::kClickRate, seconds); };
    const auto loudest = [&](const Buffer &out, double from, double to) {
        return std::max(june::highest(out[0], taps, from, to),
                        june::highest(out[1], taps, from, to));
    };
    const auto moving = [&](const Start &from, const std::vector<Event> &events) {
        return renderMoving(from, events, input, june::kClickRate, {});
    };
    std::vector<Event> up, down;
    constexpr int kSteps = 1500;
    for (int i = 1; i <= kSteps; ++i) {
        const double share = static_cast<double>(i) / kSteps;
        up.emplace_back(at(0.4 + share), "width", 100.0 * share);
        down.emplace_back(at(0.4 + share), "width", 100.0 - 100.0 * share);
    }
    for (const int mode : {1, 2, 3})
        for (const double mix : {0.0, 50.0, 100.0}) {
            const std::string name =
                "mode " + std::to_string(mode) + ", mix " + std::to_string(std::lround(mix));
            double steady = -1000.0;
            for (const double width : {0.0, 25.0, 50.0, 75.0, 100.0})
                steady =
                    std::max(steady, loudest(moving(start(mode, mix, 0.0, width), {}), 0.35, 1.85));
            for (const auto &[from, events] : {std::pair{0.0, &up}, std::pair{100.0, &down}}) {
                const double level =
                    loudest(moving(start(mode, mix, 0.0, from), *events), 0.35, 1.85);
                june::judge(name + ", width swept from " + std::to_string(std::lround(from)) +
                                " %, above the steady sound",
                            std::max(level - steady, 0.0), 0.0, 2.0, "dB");
            }
            struct Jump {
                std::string id;
                double from, to;
            };
            for (const auto &[id, from, to] :
                 {Jump{"width", 0.0, 100.0}, Jump{"width", 100.0, 0.0}, Jump{"width", 50.0, 100.0},
                  Jump{"mono_input", 0.0, 1.0}, Jump{"mono_input", 1.0, 0.0}}) {
                double level = -1000.0;
                // Four moments spread over one period of the tone.
                for (int quarter = 0; quarter < 4; ++quarter) {
                    const bool isWidth = id == "width";
                    const Start before =
                        start(mode, mix, isWidth ? 0.0 : from, isWidth ? from : 50.0);
                    level = std::max(
                        level, loudest(moving(before, {{at(0.4 + 0.25 * quarter / 200.0), id, to}}),
                                       0.35, 0.6));
                }
                june::report(name + ", " + id + " to " + std::to_string(std::lround(to)) +
                                 ", above 2 kHz",
                             level, "dBFS");
                CHECK(level <= kClickLimitDb);
            }
        }
}

// The LFO never notices, so after the change the sound is that of a device that always stood there.
TEST_CASE("june mono input and width arrive at their new value", "[stereo_moves]") {
    const Buffer input = stereoNoise(kRate, 5.0);
    const std::size_t change = samplesFor(kRate, 0.5);
    for (const int mode : {1, 2, 3}) {
        analog::june_16th::June16th device;
        REQUIRE(device.setParameter("chorus_mode", mode));
        device.prepare(kRate, june::kMaxBlock, 2);
        const std::size_t settled =
            change + static_cast<std::size_t>(device.getSettleSamples()) + samplesFor(kRate, 0.1);
        REQUIRE(settled + samplesFor(kRate, 0.5) < input[0].size());
        for (const double mono : {0.0, 1.0})
            for (const double width : {0.0, 50.0, 100.0}) {
                INFO("mode " << mode << ", to mono " << mono << ", width " << width);
                const Buffer moved = renderMoving(
                    start(mode, 50.0, 1.0 - mono, 30.0),
                    {{change, "mono_input", mono}, {change, "width", width}}, input, kRate, {});
                const Buffer always = render(start(mode, 50.0, mono, width), input);
                CHECK(analog_test::maxAbsDifference(moved, always, settled) <= kNull);
            }
    }
}

// renderMoving() also fails on any allocation, reset stage or value that is not finite.
TEST_CASE("june mono input and width under automation, at every block size", "[stereo_moves]") {
    for (const double rate : analog_test::kSampleRates) {
        const Buffer input = analog_test::programSignal(rate, 2, 0xA070);
        analog_test::Rng rng(0xA071);
        std::vector<Event> events;
        for (std::size_t at = 101; at < input[0].size();
             at += static_cast<std::size_t>(rng.uniformInt(1, 1500))) {
            const int kind = rng.uniformInt(0, 5);
            if (kind == 0)
                events.emplace_back(at, rng.uniformInt(0, 3));
            else if (kind == 1)
                events.emplace_back(at, "mix", 12.5 * rng.uniformInt(0, 8));
            else if (kind == 2)
                events.emplace_back(at, "noise", rng.uniformInt(0, 1));
            else if (kind == 3)
                events.emplace_back(at, "mono_input", rng.uniformInt(0, 1));
            else
                events.emplace_back(at, "width", 12.5 * rng.uniformInt(0, 8));
        }
        for (const Buffer &channels : {input, Buffer{input[0]}}) {
            const Buffer reference = renderMoving(1, events, channels, rate, {}, 1);
            for (const int blockSize : {7, 64, 512, june::kMaxBlock}) {
                const Buffer out = renderMoving(1, events, channels, rate, {}, blockSize);
                INFO("rate " << rate << ", " << channels.size() << " channels, block size "
                             << blockSize << ": "
                             << analog_test::describeDifference(reference, out));
                CHECK(bitIdentical(reference, out));
            }
        }
    }
}
