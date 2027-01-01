#pragma once

// Renders with controls that move at exact samples, and the lab's click readout.
#include "common/DeviceHarness.h"
#include "common/SpectrumAnalysis.h"
#include "devices/june-16th/ChorusMeter.h"
#include "devices/june-16th/June16th.h"
#include "devices/june-16th/June16thConfig.h"
#include "devices/june-16th/JuneMix.h"

#include <string_view>

namespace june {

inline constexpr int kMaxBlock = 2048;

struct Event {
    Event(std::size_t sample, int mode) : at(sample), value(mode) {}
    Event(std::size_t sample, std::string_view parameter, double newValue)
        : at(sample), id(parameter), value(newValue) {}

    std::size_t at;
    std::string_view id = "chorus_mode";
    double value;
};

// Where the controls stand before the first sample. A knob at its default is not touched.
struct Start {
    Start(int startMode, double startMix = kDefaultMix, double startNoise = 0.0,
          double startGate = 0.0, double startMono = 1.0, double startWidth = 50.0)
        : mode(startMode), mix(startMix), noise(startNoise), gate(startGate), mono(startMono),
          width(startWidth) {}
    int mode;
    double mix, noise, gate, mono, width;
};

// Events are applied exactly at their sample, between two process() calls.
inline analog_test::Buffer renderMoving(const Start &start, const std::vector<Event> &events,
                                        const analog_test::Buffer &input, double rate,
                                        const analog::june_16th::June16thConfig &config,
                                        int blockSize = 64) {
    analog::june_16th::June16th device(config);
    REQUIRE(device.setParameter("chorus_mode", start.mode));
    if (start.mix != kDefaultMix)
        REQUIRE(device.setParameter("mix", start.mix));
    if (start.noise != 0.0)
        REQUIRE(device.setParameter("noise", start.noise));
    if (start.gate != 0.0)
        REQUIRE(device.setParameter("noise_gate", start.gate));
    if (start.mono != 1.0)
        REQUIRE(device.setParameter("mono_input", start.mono));
    if (start.width != 50.0)
        REQUIRE(device.setParameter("width", start.width));
    device.prepare(rate, kMaxBlock, static_cast<int>(input.size()));
    analog_test::BlockRenderer renderer(device, input);
    std::size_t position = 0;
    std::size_t next = 0;
    while (!renderer.finished()) {
        for (; next < events.size() && events[next].at == position; ++next)
            REQUIRE(device.setParameter(events[next].id, events[next].value));
        std::size_t count =
            std::min(static_cast<std::size_t>(blockSize), input[0].size() - position);
        if (next < events.size())
            count = std::min(count, events[next].at - position);
        renderer.step(static_cast<int>(count));
        position += count;
    }
    CHECK(renderer.allocationEvents() == 0u);
    CHECK(device.getStageResetCount() == 0u);
    CHECK(analog_test::allFinite(renderer.output()));
    return renderer.output();
}

inline constexpr double kClickRate = 96000.0;

// Blackman-Harris band-pass, as in the lab's click readout. Zero delay: see highest().
inline Signal bandTaps(double low, double high) {
    constexpr int kHalf = 511;
    const auto lowPass = [](double hz, int n) {
        const double x = 2.0 * hz / kClickRate;
        return n == 0 ? x : std::sin(kPi * x * n) / (kPi * n);
    };
    Signal taps;
    for (int n = -kHalf; n <= kHalf; ++n) {
        const double turn = kPi * (n + kHalf) / kHalf;
        const double window = 0.35875 - 0.48829 * std::cos(turn) + 0.14128 * std::cos(2.0 * turn) -
                              0.01168 * std::cos(3.0 * turn);
        taps.push_back(static_cast<float>(window * (lowPass(high, n) - lowPass(low, n))));
    }
    return taps;
}

// Highest sample of the band between two moments, in dBFS.
inline double highest(const Signal &x, const Signal &taps, double from, double to) {
    const std::size_t half = taps.size() / 2;
    const std::size_t begin = analog_test::samplesFor(kClickRate, from),
                      end = analog_test::samplesFor(kClickRate, to);
    REQUIRE((begin >= half && end + half <= x.size()));
    // The convolution goes by blocks through an FFT; the first taps of a block's output are
    // wrapped.
    constexpr std::size_t kSize = 8192;
    const std::size_t fresh = kSize - taps.size() + 1;
    std::vector<Complex> filter(kSize), block(kSize);
    for (std::size_t k = 0; k < taps.size(); ++k)
        filter[k] = double{taps[taps.size() - 1 - k]};
    analog_test::fftInPlace(filter);
    double peak = 0.0;
    for (std::size_t n = begin; n < end; n += fresh) {
        const std::size_t first = n - half;
        for (std::size_t i = 0; i < kSize; ++i)
            block[i] = first + i < x.size() ? double{x[first + i]} : 0.0;
        analog_test::fftInPlace(block);
        for (std::size_t i = 0; i < kSize; ++i)
            block[i] = std::conj(block[i] * filter[i]);
        analog_test::fftInPlace(block);
        for (std::size_t i = 0; i < std::min(fresh, end - n); ++i)
            peak = std::max(peak, std::abs(block[taps.size() - 1 + i].real()) / kSize);
    }
    return analog_test::gainToDb(peak);
}

} // namespace june
