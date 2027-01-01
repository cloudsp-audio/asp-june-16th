#pragma once

// Readouts for a chorus: tone level and phase, delay over time, LFO rate and shape. They know
// nothing about the device; june_meter_test.cpp checks them on made-up signals.
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdio>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

namespace june {

using Signal = std::vector<float>;
using Complex = std::complex<double>;

inline constexpr double kPi = std::numbers::pi;
inline constexpr double kDegrees = 180.0 / kPi;
inline constexpr double kAmplitude = 0.0316227766; // -30 dBFS
inline constexpr double kPanelRate = 96000.0;
inline constexpr double kSettle = 1.2; // s; the slowest filters, two of about 70 ms, to -120 dB

inline double toDb(double gain) { return 20.0 * std::log10(gain); }
inline double cents(double delaySlope) { return 1200.0 * std::log2(1.0 - delaySlope); }
inline double wrapDegrees(double degrees) { return std::remainder(degrees, 360.0); }

// Every target is one number and the verdict is the error from it. A NaN fails.
inline void judge(const std::string &what, double measured, double target, double tolerance,
                  const char *unit) {
    const double error = measured - target;
    const bool met = std::abs(error) <= tolerance;
    std::printf("%-46s target %10.4f %s | measured %10.4f | error %+.4f | tolerance %.4f: %s\n",
                what.c_str(), target, unit, measured, error, tolerance, met ? "met" : "MISSED");
    INFO(what << ": target " << target << ", measured " << measured << " " << unit);
    CHECK(met);
}

inline void report(const std::string &what, double measured, const char *unit) {
    std::printf("%-46s %10.4f %s (no verdict)\n", what.c_str(), measured, unit);
}

struct Tone {
    double hz;
    double amplitude;
};

inline Signal tones(const std::vector<Tone> &parts, double rate, double seconds) {
    Signal out(static_cast<std::size_t>(std::llround(seconds * rate)));
    for (std::size_t n = 0; n < out.size(); ++n) {
        double sum = 0.0;
        for (const Tone &tone : parts)
            sum += tone.amplitude * std::sin(2.0 * kPi * tone.hz * static_cast<double>(n) / rate);
        out[n] = static_cast<float>(sum);
    }
    return out;
}

inline std::vector<double> hannWindow(std::size_t length) {
    std::vector<double> window(length);
    double sum = 0.0;
    for (std::size_t i = 0; i < length; ++i)
        sum += window[i] = 0.5 - 0.5 * std::cos(2.0 * kPi * (static_cast<double>(i) + 0.5) /
                                                static_cast<double>(length));
    for (double &w : window)
        w /= sum;
    return window;
}

// Output over input for the input amplitude * sin(2 pi hz n / rate), Hann window from `start`.
inline Complex readTone(const Signal &x, std::size_t start, const std::vector<double> &window,
                        double rate, const Tone &tone) {
    REQUIRE(start + window.size() <= x.size());
    const double step = 2.0 * kPi * tone.hz / rate;
    const Complex turn = std::polar(1.0, -step);
    Complex carrier = std::polar(1.0, -std::fmod(step * static_cast<double>(start), 2.0 * kPi));
    Complex sum = 0.0;
    for (std::size_t i = 0; i < window.size(); ++i) {
        sum += window[i] * static_cast<double>(x[start + i]) * carrier;
        carrier *= turn;
    }
    return sum * Complex(0.0, 2.0 / tone.amplitude);
}

// Values at start + k * step seconds.
template <class Value> struct Curve {
    double start = 0.0, step = 0.0;
    std::vector<Value> values;
    [[nodiscard]] double time(std::size_t k) const { return start + step * static_cast<double>(k); }
};

inline Curve<Complex> trackTone(const Signal &x, double rate, const Tone &tone, double from) {
    const auto window = hannWindow(static_cast<std::size_t>(std::llround(4.0 * rate / tone.hz)));
    const auto hop = static_cast<std::size_t>(std::llround(rate / tone.hz));
    const auto first = static_cast<std::size_t>(from * rate);
    Curve<Complex> track{
        (static_cast<double>(first) + 0.5 * static_cast<double>(window.size() - 1)) / rate,
        static_cast<double>(hop) / rate,
        {}};
    for (std::size_t n = first; n + window.size() <= x.size(); n += hop)
        track.values.push_back(readTone(x, n, window, rate, tone));
    REQUIRE(track.values.size() > 2);
    return track;
}

// Delay in ms after taking away the phase of the filters. Known up to whole periods of the tone.
inline Curve<double> delayFrom(const Curve<Complex> &track, double hz, double filterDegrees) {
    Curve<double> delay{track.start, track.step, {}};
    double phase = 0.0;
    Complex previous = std::polar(1.0, filterDegrees / kDegrees);
    for (const Complex &value : track.values) {
        phase += std::arg(value * std::conj(previous));
        previous = value;
        delay.values.push_back(-1000.0 * phase / (2.0 * kPi * hz));
    }
    return delay;
}

inline double mean(const std::vector<double> &values, std::size_t count) {
    double sum = 0.0;
    for (std::size_t i = 0; i < count; ++i)
        sum += values[i];
    return sum / static_cast<double>(count);
}

// Moves the fine curve (1 kHz) by whole ms onto the coarse one (100 Hz, clear up to 10 ms).
inline void chooseBranch(Curve<double> &fine, Curve<double> coarse) {
    const double coarseLift = 10.0 * std::floor(coarse.values.front() / 10.0);
    double difference = 0.0;
    std::size_t count = 0;
    for (std::size_t k = 0; k < coarse.values.size(); ++k) {
        const auto i = std::llround((coarse.time(k) - fine.start) / fine.step);
        if (i < 0 || i >= static_cast<long long>(fine.values.size()))
            continue;
        difference += coarse.values[k] - coarseLift - fine.values[static_cast<std::size_t>(i)];
        ++count;
    }
    REQUIRE(count > 0);
    const double lift = std::round(difference / static_cast<double>(count));
    for (double &value : fine.values)
        value += lift;
}

template <std::size_t N>
std::array<double, N> solveLinear(std::array<std::array<double, N + 1>, N> m) {
    for (std::size_t pivot = 0; pivot < N; ++pivot) {
        std::size_t best = pivot;
        for (std::size_t r = pivot + 1; r < N; ++r)
            if (std::abs(m[r][pivot]) > std::abs(m[best][pivot]))
                best = r;
        std::swap(m[pivot], m[best]);
        for (std::size_t r = 0; r < N; ++r) {
            if (r == pivot)
                continue;
            const double factor = m[r][pivot] / m[pivot][pivot];
            for (std::size_t c = pivot; c <= N; ++c)
                m[r][c] -= factor * m[pivot][c];
        }
    }
    std::array<double, N> solution{};
    for (std::size_t r = 0; r < N; ++r)
        solution[r] = m[r][N] / m[r][r];
    return solution;
}

// Least squares: rowAt(k) gives the N basis values and, last, the measured value.
template <std::size_t N, class RowAt>
std::array<double, N> leastSquares(std::size_t count, RowAt &&rowAt) {
    std::array<std::array<double, N + 1>, N> m{};
    for (std::size_t k = 0; k < count; ++k) {
        const std::array<double, N + 1> row = rowAt(k);
        for (std::size_t r = 0; r < N; ++r)
            for (std::size_t c = 0; c <= N; ++c)
                m[r][c] += row[r] * row[c];
    }
    return solveLinear<N>(m);
}

// curve = mean + sum over k of amplitude[k] * cos(2 pi (k + 1) hz t + phase[k]), phases in rad.
struct HarmonicFit {
    double hz = 0.0, mean = 0.0, squaredError = 0.0;
    std::array<double, 3> amplitude{}, phase{};
};

inline HarmonicFit fitHarmonicsAt(const Curve<double> &curve, double hz) {
    const double offset = mean(curve.values, curve.values.size());
    const auto rowAt = [&](std::size_t k) {
        const double angle = 2.0 * kPi * hz * curve.time(k);
        const double c = std::cos(angle), s = std::sin(angle);
        const double c2 = c * c - s * s, s2 = 2.0 * c * s;
        return std::array<double, 8>{
            1.0, c, s, c2, s2, c2 * c - s2 * s, s2 * c + c2 * s, curve.values[k] - offset};
    };
    const auto x = leastSquares<7>(curve.values.size(), rowAt);
    HarmonicFit fit;
    fit.hz = hz;
    fit.mean = x[0] + offset;
    for (std::size_t h = 0; h < 3; ++h) {
        fit.amplitude[h] = std::hypot(x[2 * h + 1], x[2 * h + 2]);
        fit.phase[h] = std::atan2(-x[2 * h + 2], x[2 * h + 1]);
    }
    for (std::size_t k = 0; k < curve.values.size(); ++k) {
        const auto row = rowAt(k);
        double error = row[7];
        for (std::size_t i = 0; i < 7; ++i)
            error -= x[i] * row[i];
        fit.squaredError += error * error;
    }
    return fit;
}

// Finds the rate within 15 % of nominalHz.
inline HarmonicFit fitHarmonics(const Curve<double> &curve, double nominalHz) {
    const double seconds = curve.step * static_cast<double>(curve.values.size());
    double width = 0.1 / seconds;
    HarmonicFit best = fitHarmonicsAt(curve, nominalHz);
    const auto tryAt = [&](double hz) {
        const HarmonicFit fit = fitHarmonicsAt(curve, hz);
        if (fit.squaredError < best.squaredError)
            best = fit;
    };
    for (double hz = 0.85 * nominalHz; hz <= 1.15 * nominalHz; hz += width)
        tryAt(hz);
    for (; width > 1e-7 * nominalHz; width *= 0.5) {
        const double centre = best.hz;
        tryAt(centre - width);
        tryAt(centre + width);
    }
    return best;
}

// A triangle read by straight lines through the middle of both sides; the corners are where the
// lines meet. `rounding` is the length of the running mean that would blunt the corners as much,
// and `bend` how far the middle leaves the line between the corners.
struct TriangleFit {
    double shortest = 0.0, longest = 0.0, riseShare = 0.0;
    double risingSlope = 0.0, fallingSlope = 0.0; // s per s for a curve in ms
    double rounding = 0.0;                        // share of the period
    double bend = 0.0;
};

inline TriangleFit fitTriangle(const Curve<double> &curve, const HarmonicFit &sine) {
    std::vector<std::pair<double, double>> rising, falling;
    for (std::size_t k = 0; k < curve.values.size(); ++k) {
        // Position 0 is the lowest point of the fundamental.
        double p = sine.hz * curve.time(k) + sine.phase[0] / (2.0 * kPi) + 0.5;
        p -= std::floor(p);
        if (p > 0.06 && p < 0.42)
            rising.emplace_back(p, curve.values[k]);
        if (p > 0.58 && p < 0.92)
            falling.emplace_back(p, curve.values[k]);
    }
    const auto line = [](const std::vector<std::pair<double, double>> &points) {
        return leastSquares<2>(points.size(), [&](std::size_t k) {
            return std::array<double, 3>{1.0, points[k].first, points[k].second};
        });
    };
    const auto up = line(rising), down = line(falling);
    const double top = (down[0] - up[0]) / (up[1] - down[1]);
    const double bottom = (down[0] + down[1] - up[0]) / (up[1] - down[1]);

    TriangleFit fit;
    fit.longest = up[0] + up[1] * top;
    fit.shortest = up[0] + up[1] * bottom;
    fit.riseShare = top - bottom;
    fit.risingSlope = up[1] * sine.hz / 1000.0;
    fit.fallingSlope = down[1] * sine.hz / 1000.0;
    const auto [lowest, highest] = std::minmax_element(curve.values.begin(), curve.values.end());
    const double blunt = std::max(fit.longest - *highest, *lowest - fit.shortest);
    fit.rounding = 8.0 * blunt / (up[1] - down[1]);

    const auto curvature = [](const std::vector<std::pair<double, double>> &points, double from,
                              double to) {
        return leastSquares<3>(points.size(), [&](std::size_t k) {
            const double u = 2.0 * (points[k].first - from) / (to - from) - 1.0;
            return std::array<double, 4>{1.0, u, u * u, points[k].second};
        })[2];
    };
    fit.bend = 0.5 * std::abs(curvature(rising, bottom, top) + curvature(falling, top, bottom + 1));
    return fit;
}

// Pitch shift over time from the slope of a delay curve in ms.
inline Curve<double> centsCurve(const Curve<double> &delay) {
    Curve<double> out{delay.start + delay.step, delay.step, {}};
    for (std::size_t k = 1; k + 1 < delay.values.size(); ++k)
        out.values.push_back(
            cents((delay.values[k + 1] - delay.values[k - 1]) / (2000.0 * delay.step)));
    return out;
}

// Level of the first pair of sidebands (power mean of both) against the centre line, in dB.
inline double firstSidebandDb(const Curve<Complex> &track, double modulationHz) {
    const auto window = hannWindow(track.values.size());
    const auto line = [&](double hz) {
        Complex sum = 0.0;
        for (std::size_t k = 0; k < window.size(); ++k)
            sum += window[k] * track.values[k] * std::polar(1.0, -2.0 * kPi * hz * track.time(k));
        return std::norm(sum);
    };
    return 10.0 * std::log10(0.5 * (line(modulationHz) + line(-modulationHz)) / line(0.0));
}

inline double rms(const Signal &x, std::size_t from, std::size_t count) {
    REQUIRE(from + count <= x.size());
    double sum = 0.0;
    for (std::size_t n = from; n < from + count; ++n)
        sum += static_cast<double>(x[n]) * static_cast<double>(x[n]);
    return std::sqrt(sum / static_cast<double>(count));
}

// Best straight line phase = constant + slope * hz through the points.
struct PhaseLine {
    double constant, slope;
};
inline PhaseLine fitPhaseLine(const std::vector<double> &hz, const std::vector<double> &degrees) {
    const auto x = leastSquares<2>(
        hz.size(), [&](std::size_t k) { return std::array<double, 3>{1.0, hz[k], degrees[k]}; });
    return {x[0], x[1]};
}

inline void unwrapDegrees(std::vector<double> &degrees) {
    for (std::size_t k = 1; k < degrees.size(); ++k)
        degrees[k] = degrees[k - 1] + wrapDegrees(degrees[k] - degrees[k - 1]);
}

} // namespace june
