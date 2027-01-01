#include "ParameterLayout.h"

#include "devices/june-16th/June16thParameters.h"
#include "dsp/GainTrim.h"
#include "parameters/ParameterText.h"
#include "parameters/ShortNamedParameter.h"

#include <cmath>
#include <memory>

namespace analog::june_16th::shell {

namespace {

using analog::parameters::ShortNamed;
using analog::parameters::ShortNames;

constexpr int versionHint = 1;
// The shell starts with the noise on; the core's own table keeps it off.
constexpr bool noiseDefault = true;

// Width is stored as 0..100 and shown as -100..+100: 50 reads as 0 %.
juce::String widthText(float raw) {
    // Rounded first so 0.0 gets no sign; "+ 0.0f" turns -0 into 0.
    const float shown = std::round((raw - 50.0f) * 20.0f) / 10.0f + 0.0f;
    const auto text = analog::parameters::percentText(shown);
    return shown > 0.0f ? "+" + text : text;
}

juce::AudioParameterFloatAttributes widthAttributes(float defaultRaw) {
    return juce::AudioParameterFloatAttributes{}
        .withStringFromValueFunction([](float raw, int) { return widthText(raw); })
        .withValueFromStringFunction([defaultRaw](const juce::String &text) {
            const auto shown = analog::parameters::parsePercent(text, -100.0f, 100.0f);
            return shown ? *shown * 0.5f + 50.0f : defaultRaw;
        });
}

// Unreadable text gives the default, as for every other value.
juce::AudioParameterChoiceAttributes modeAttributes(const juce::StringArray &names,
                                                    int defaultIndex) {
    return juce::AudioParameterChoiceAttributes{}.withValueFromStringFunction(
        [names, defaultIndex](const juce::String &text) {
            const int index = names.indexOf(text.removeCharacters(" \t"), true);
            return index >= 0 ? index : defaultIndex;
        });
}

} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    const ParameterInfo &mode = parameterInfo[chorusMode];
    const juce::StringArray modeNames{"Off", "I", "II", "I+II"};
    const int modeDefault = juce::roundToInt(mode.defaultValue);
    layout.add(std::make_unique<ShortNamed<juce::AudioParameterChoice>>(
        ShortNames{"ChorMode", "ChMd"},
        juce::ParameterID{juce::String(mode.id.data(), mode.id.size()), versionHint}, "Chorus Mode",
        modeNames, modeDefault, modeAttributes(modeNames, modeDefault)));
    const ParameterInfo &blend = parameterInfo[mix];
    const auto minimum = static_cast<float>(blend.minimum);
    const auto maximum = static_cast<float>(blend.maximum);
    const auto start = static_cast<float>(blend.defaultValue);
    layout.add(std::make_unique<ShortNamed<juce::AudioParameterFloat>>(
        ShortNames{"Dry/Wet", "D/W"},
        juce::ParameterID{juce::String(blend.id.data(), blend.id.size()), versionHint}, "Dry/Wet",
        juce::NormalisableRange<float>(minimum, maximum, 0.01f), start,
        analog::parameters::percentAttributes(minimum, maximum, start)));
    const ParameterInfo &hiss = parameterInfo[noise];
    layout.add(std::make_unique<ShortNamed<juce::AudioParameterBool>>(
        ShortNames{"Noise", "Nois"},
        juce::ParameterID{juce::String(hiss.id.data(), hiss.id.size()), versionHint}, "Noise",
        noiseDefault, analog::parameters::switchAttributes("On", "Off", noiseDefault)));
    const ParameterInfo &gate = parameterInfo[noiseGate];
    layout.add(std::make_unique<ShortNamed<juce::AudioParameterBool>>(
        ShortNames{"NoisGate", "NGat"},
        juce::ParameterID{juce::String(gate.id.data(), gate.id.size()), versionHint}, "Noise Gate",
        gate.defaultValue >= 0.5,
        analog::parameters::switchAttributes("On", "Off", gate.defaultValue >= 0.5)));
    const ParameterInfo &mono = parameterInfo[monoInput];
    layout.add(std::make_unique<ShortNamed<juce::AudioParameterBool>>(
        ShortNames{"Mono In", "MnIn"},
        juce::ParameterID{juce::String(mono.id.data(), mono.id.size()), versionHint}, "Mono Input",
        mono.defaultValue >= 0.5,
        analog::parameters::switchAttributes("On", "Off", mono.defaultValue >= 0.5)));
    const ParameterInfo &spread = parameterInfo[width];
    const auto spreadMinimum = static_cast<float>(spread.minimum);
    const auto spreadMaximum = static_cast<float>(spread.maximum);
    const auto spreadStart = static_cast<float>(spread.defaultValue);
    layout.add(std::make_unique<ShortNamed<juce::AudioParameterFloat>>(
        ShortNames{"Width", "Wdth"},
        juce::ParameterID{juce::String(spread.id.data(), spread.id.size()), versionHint}, "Width",
        juce::NormalisableRange<float>(spreadMinimum, spreadMaximum, 0.01f), spreadStart,
        widthAttributes(spreadStart)));
    constexpr float trimMinimum = analog::shared::GainTrim::kMinGainDb;
    constexpr float trimMaximum = analog::shared::GainTrim::kMaxGainDb;
    layout.add(std::make_unique<ShortNamed<juce::AudioParameterFloat>>(
        ShortNames{"Out Trim", "OutT"}, juce::ParameterID{outTrimId, versionHint}, "Output Trim",
        juce::NormalisableRange<float>(trimMinimum, trimMaximum, 0.1f), 0.0f,
        analog::parameters::gainDbAttributes(trimMinimum, trimMaximum, 0.0f)));
    layout.add(std::make_unique<ShortNamed<juce::AudioParameterBool>>(
        ShortNames{"Bypass", "Byp"}, juce::ParameterID{bypassId, versionHint}, "Bypass", false,
        analog::parameters::switchAttributes("Bypassed", "Active", false)));
    // After the older parameters, so their host order does not move.
    layout.add(std::make_unique<ShortNamed<juce::AudioParameterFloat>>(
        ShortNames{"In Trim", "InTr"}, juce::ParameterID{inTrimId, versionHint}, "Input Trim",
        juce::NormalisableRange<float>(trimMinimum, trimMaximum, 0.1f), 0.0f,
        analog::parameters::gainDbAttributes(trimMinimum, trimMaximum, 0.0f)));
    layout.add(std::make_unique<ShortNamed<juce::AudioParameterFloat>>(
        ShortNames{"Mix", "Mix"}, juce::ParameterID{mixId, versionHint}, "Mix",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 100.0f,
        analog::parameters::percentAttributes(0.0f, 100.0f, 100.0f)));
    return layout;
}

} // namespace analog::june_16th::shell
