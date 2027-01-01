#pragma once

#include "Oversampling.h"
#include "abcompare/AbCompare.h"
#include "devices/june-16th/June16th.h"
#include "devices/june-16th/June16thParameters.h"
#include "dsp/DryWetMix.h"
#include "dsp/GainTrim.h"
#include "presets/PresetManager.h"
#include "ui/topbar/OversamplingDiagnostics.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <memory>

struct June16thEditorResources;

// Thin host wrapper: parameters, state, bypass and block chunking. All sound lives in core/. The
// model runs at the host's rate, live and offline, and has no latency.
class June16thProcessor final : public juce::AudioProcessor,
                                private juce::AudioProcessorValueTreeState::Listener,
                                private juce::ValueTree::Listener,
                                private juce::Timer {
  public:
    June16thProcessor();
    ~June16thProcessor() override;

    // Stores the current oversampling settings, UI scale and renderer as startup defaults.
    void saveStartupDefaults();

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &) override;
    using AudioProcessor::processBlock;
    bool isBusesLayoutSupported(const BusesLayout &layouts) const override;
    juce::AudioProcessorParameter *getBypassParameter() const override;

    juce::AudioProcessorEditor *createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return tailSeconds_.load(); }

    // One program per factory preset, in the fixed order; host loads them from the built-in bytes.
    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram_; }
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int, const juce::String &) override {}

    void getStateInformation(juce::MemoryBlock &destination) override;
    void setStateInformation(const void *data, int sizeInBytes) override;

    analog::presets::PresetManager &presetManager() noexcept { return presets_; }
    analog::abcompare::AbCompare &abCompare() noexcept { return abCompare_; }
    // For the top bar's oversampling menu.
    OversamplingDiagnosticsView oversamplingDiagnostics() const;

  private:
    void pushParametersToDevice() noexcept;
    void pushChangedParametersToDevice() noexcept;
    void copyMonoInputToBothOutputs(juce::AudioBuffer<float> &buffer) const noexcept;
    void processChunk(juce::AudioBuffer<float> &buffer, int start, int count,
                      int channels) noexcept;
    void loadDefaultPreset();
    void refreshTrimLinkFlag();
    // True if a trim moved since the last call; mirrors it while linked.
    bool mirrorLinkedTrims();
    void wakeTimer();
    void parameterChanged(const juce::String &id, float value) override;
    void valueTreePropertyChanged(juce::ValueTree &tree, const juce::Identifier &property) override;
    void timerCallback() override;

    juce::AudioProcessorValueTreeState parameters_;
    analog::presets::PresetManager presets_;
    analog::abcompare::AbCompare abCompare_;
    int currentProgram_ = 0;
    std::array<std::atomic<float> *, analog::june_16th::parameterCount> rawValues_{};
    std::array<float, analog::june_16th::parameterCount> sentValues_{};
    std::atomic<float> *bypassRaw_ = nullptr;
    std::atomic<float> *inTrimRaw_ = nullptr;
    std::atomic<float> *outTrimRaw_ = nullptr;
    std::atomic<float> *mixRaw_ = nullptr;
    analog::june_16th::June16th device_;
    June16thOversampling oversampling_;
    int sentFactor_ = 0; // audio thread (or prepare) only
    analog::shared::GainTrim inTrim_;
    analog::shared::GainTrim outTrim_;
    analog::shared::DryWetMix mix_;
    juce::AudioBuffer<float> dryBuffer_;
    juce::SmoothedValue<float> wetGain_{1.0f};
    std::atomic<double> tailSeconds_{0.0};
    std::atomic<bool> deviceReady_{false};
    std::atomic<bool> trimLinked_{false};
    std::atomic<bool> inTrimTouched_{false};
    std::atomic<bool> outTrimTouched_{false};
    int maxBlockSize_ = 1;
    // Parsed editor artwork and fonts, made by the first editor and reused by later ones.
    std::unique_ptr<June16thEditorResources> editorResources_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(June16thProcessor)
};
