#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace analog::june_16th::shell {

constexpr const char *bypassId = "x_bypass";
constexpr const char *inTrimId = "x_trim_in";
constexpr const char *outTrimId = "x_trim_out";
// The top bar's Mix. The device has its own "mix" (the panel's Dry/Wet).
constexpr const char *mixId = "x_mix";

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

} // namespace analog::june_16th::shell
