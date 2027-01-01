#pragma once

#include "dsp/oversampling/OversamplingController.h"
#include "ui/topbar/OversamplingDiagnostics.h"

#include <juce_data_structures/juce_data_structures.h>

#include <atomic>
#include <cstdint>

// The model oversamples its own soft curve, so the shared OversampledDevice is not used: this
// keeps the shared settings and publishes what the oversampling menu reads.
class June16thOversampling {
  public:
    // Message thread.
    void readSettings(const juce::ValueTree &state);

    analog::shared::OversamplingFactor realtimeFactor() const noexcept { return realtime_.load(); }
    analog::shared::OversamplingFactor offlineFactor() const noexcept { return offline_.load(); }
    analog::shared::OversamplingPhase realtimePhase() const noexcept { return phase_.load(); }
    analog::shared::OversamplingPhase offlinePhase() const noexcept { return offlinePhase_.load(); }

    // With no audio running; an online prepare ends a running offline pass.
    void prepare(double sampleRate, bool nonRealtime) noexcept;
    // Audio thread, once per block: the factor this block runs at.
    int beginBlock(bool nonRealtime, int numSamples) noexcept;
    // latencySamples is the model's own answer; negative while the host has not prepared it.
    OversamplingDiagnosticsView view(double latencySamples) const noexcept;

  private:
    int wantedFactor(bool nonRealtime) const noexcept;
    void endPass() noexcept;

    std::atomic<analog::shared::OversamplingFactor> realtime_{
        analog::shared::OversamplingFactor::x1};
    std::atomic<analog::shared::OversamplingFactor> offline_{
        analog::shared::OversamplingFactor::x1};
    std::atomic<analog::shared::OversamplingPhase> phase_{
        analog::shared::OversamplingPhase::ZeroLatency};
    std::atomic<analog::shared::OversamplingPhase> offlinePhase_{
        analog::shared::OversamplingPhase::ZeroLatency};

    analog::shared::OversamplingStatus status_;
    // Written by the audio thread (or prepare) only.
    double sampleRate_ = 48000.0;
    bool passRunning_ = false;
    std::uint64_t passSamples_ = 0;
    std::uint64_t passCount_ = 0;
    int passFactor_ = 1;
    bool passFactorChanged_ = false;
};
