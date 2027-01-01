#include "Oversampling.h"

#include "oversampling/OversamplingState.h"

using analog::shared::OversamplingFactor;
using analog::shared::OversamplingPhase;
namespace oversampling = analog::oversampling;

void June16thOversampling::readSettings(const juce::ValueTree &state) {
    realtime_ = oversampling::factorFromNumber(state[oversampling::realtimeFactorKey])
                    .value_or(oversampling::defaultRealtimeFactor);
    offline_ = oversampling::factorFromNumber(state[oversampling::offlineFactorKey])
                   .value_or(oversampling::defaultOfflineFactor);
    phase_ = oversampling::phaseFromToken(state[oversampling::phaseKey].toString())
                 .value_or(oversampling::defaultPhase);
    offlinePhase_ = oversampling::phaseFromToken(state[oversampling::offlinePhaseKey].toString())
                        .value_or(oversampling::defaultOfflinePhase);
}

int June16thOversampling::wantedFactor(bool nonRealtime) const noexcept {
    const auto setting = analog::shared::OversamplingController::wantedSetting(
        nonRealtime, realtime_.load(), offline_.load(),
        nonRealtime ? offlinePhase_.load() : phase_.load());
    return analog::shared::factorValue(setting.factor);
}

void June16thOversampling::prepare(double sampleRate, bool nonRealtime) noexcept {
    sampleRate_ = sampleRate;
    if (!nonRealtime)
        endPass();
}

int June16thOversampling::beginBlock(bool nonRealtime, int numSamples) noexcept {
    const int factor = wantedFactor(nonRealtime);
    if (!nonRealtime) {
        endPass();
        return factor;
    }
    if (numSamples <= 0)
        return factor;
    if (!passRunning_) {
        passRunning_ = true;
        passSamples_ = 0;
        passFactorChanged_ = false;
        passFactor_ = factor;
        ++passCount_;
    }
    passFactorChanged_ = passFactorChanged_ || factor != passFactor_;
    passFactor_ = factor;
    passSamples_ += static_cast<std::uint64_t>(numSamples);
    status_.publishOfflinePass(true, static_cast<double>(passSamples_) / sampleRate_,
                               static_cast<OversamplingFactor>(passFactor_), passFactorChanged_,
                               passCount_);
    return factor;
}

void June16thOversampling::endPass() noexcept {
    if (!passRunning_)
        return;
    passRunning_ = false;
    status_.publishOfflinePass(false, static_cast<double>(passSamples_) / sampleRate_,
                               static_cast<OversamplingFactor>(passFactor_), passFactorChanged_,
                               passCount_);
}

OversamplingDiagnosticsView June16thOversampling::view(double latencySamples) const noexcept {
    const auto status = status_.read();
    OversamplingDiagnosticsView view;
    view.realtimeLatencySamples = latencySamples;
    view.offlinePassRunning = status.offlinePassRunning;
    view.lastOfflinePassSeconds = status.lastOfflinePassSeconds;
    view.lastOfflinePassFactor = static_cast<int>(status.lastOfflinePassFactor);
    view.hasOfflinePass = status.offlinePassCount > 0;
    return view;
}
