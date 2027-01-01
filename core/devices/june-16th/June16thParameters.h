#pragma once

#include <array>
#include <cstddef>
#include <string_view>

// Spec section 3 "Parameters". PROPOSED: the IDs freeze at the first release.
namespace analog::june_16th {

enum Parameter : std::size_t {
    chorusMode,
    mix,
    noise,
    noiseGate,
    monoInput,
    width,
    parameterCount
};

// The steps 0 to 3 of chorus_mode.
enum class Mode { off, one, two, oneAndTwo };

struct ParameterInfo {
    std::string_view id;
    double minimum;
    double maximum;
    double defaultValue;
};

inline constexpr std::array<ParameterInfo, parameterCount> parameterInfo{{
    {"chorus_mode", 0.0, 3.0, 1.0},
    {"mix", 0.0, 100.0, 50.0},     // %
    {"noise", 0.0, 1.0, 0.0},      // 0 (off) or 1 (on)
    {"noise_gate", 0.0, 1.0, 0.0}, // 0 (off) or 1 (on)
    {"mono_input", 0.0, 1.0, 1.0}, // 0 (off) or 1 (on)
    {"width", 0.0, 100.0, 50.0},   // %; 0 is mono, 50 the natural sound
}};

} // namespace analog::june_16th
