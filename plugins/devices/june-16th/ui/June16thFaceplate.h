#pragma once

#include "June16thArt.h"
#include "June16thControls.h"
#include "ui/topbar/TopBarTheme.h"
#include "ui/topbar/ValueEntry.h"
#include "ui/topbar/ValueReadout.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <memory>

// The 1000x276 hardware front. The three type buttons are linked to the chorus mode and to
// bypass: pressing the sounding type bypasses the plugin.
class June16thFaceplate final : public juce::Component {
  public:
    static constexpr int baseWidth = 1000;
    static constexpr int baseHeight = 276;
    static const juce::Colour plateColour;

    June16thFaceplate(juce::AudioProcessorValueTreeState &parameters, June16thArt &art);
    ~June16thFaceplate() override;

    void paint(juce::Graphics &graphics) override;
    // The parameter a control stands for, or null: for the host's right-click menu.
    static const juce::AudioProcessorParameter *hostParameterOf(juce::Component &component);

  private:
    void linkParameters(juce::AudioProcessorValueTreeState &parameters);
    void showTypes();
    void pressType(int mode);
    void showReadout(const June16thFader &fader, bool shown);
    void openTypeIn(June16thFader &fader);
    void closeTypeInLater();
    static juce::Rectangle<int> readoutBoundsFor(const June16thFader &fader);

    June16thArt &art_;
    const analog::topbar::Theme theme_;
    juce::RangedAudioParameter &mode_;
    juce::RangedAudioParameter &bypass_;

    std::array<std::unique_ptr<June16thTypeButton>, 3> types_;
    std::array<std::unique_ptr<June16thLamp>, 3> lamps_;
    std::unique_ptr<June16thSwitch> mono_, noise_, gate_;
    std::unique_ptr<June16thFader> mix_, width_;
    analog::topbar::ValueReadout readout_;
    std::unique_ptr<analog::topbar::ValueEntryBox> typeIn_;

    std::unique_ptr<juce::ParameterAttachment> modeLink_, bypassLink_, monoLink_, noiseLink_,
        gateLink_;
    // The faders read their parameters on this clock: a listener would post a message from the
    // audio thread for every change.
    std::unique_ptr<juce::VBlankAttachment> faderClock_;
    double lastFaderUpdate_ = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(June16thFaceplate)
};
