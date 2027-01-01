#include "PluginProcessor.h"

#include "AnimationState.h"
#include "GpuAccelerationState.h"
#include "ParameterLayout.h"
#include "PluginEditor.h"
#include "StartupDefaults.h"
#include "TrimLinkProperty.h"
#include "UiScaleProperty.h"
#include "oversampling/OversamplingState.h"
#include "parameters/FactoryPresetHistory.h"
#include "parameters/FactoryPresets.h"

#include <algorithm>
#include <cmath>
#include <exception>

namespace {

using namespace analog::june_16th;
namespace oversampling = analog::oversampling;

constexpr int maxDeviceChannels = 2;
constexpr double bypassFadeSeconds = 0.01;
constexpr const char *productSlug = "june-16th";
const juce::StringArray globalParameterIds{shell::bypassId};
// Global options: live in the settings file only, never in the saved state, presets or A/B.
const char *const globalStateKeys[] = {uiScalePercentKey,
                                       analog::settings::gpuAccelerationKey,
                                       analog::settings::animationsKey,
                                       oversampling::realtimeFactorKey,
                                       oversampling::offlineFactorKey,
                                       oversampling::phaseKey,
                                       oversampling::offlinePhaseKey};

// Root properties written only into the saved session, never kept in the live state.
constexpr int stateVersion = 1;
constexpr const char *stateVersionKey = "x_state_version";
constexpr const char *pluginSlugKey = "x_plugin";
constexpr const char *pluginVersionKey = "x_plugin_version";

constexpr float trimMirrorToleranceDb = 0.01f;
// The latency/trim-link poll runs at 10 Hz while there is work and slows to 2 Hz when idle.
// Changes made on the message thread wake it at once; audio-thread changes (automation, the
// VST3 render-mode switch) wait for the next poll, as no lock-free wake exists.
constexpr int activePollMs = 100;
constexpr int idlePollMs = 500;
constexpr int idlePollStepMs = 100;

analog::presets::PresetConfig createPresetConfig() {
    analog::presets::PresetConfig config;
    config.pluginId = productSlug;
    config.pluginName = JucePlugin_Name;
    config.userFolder = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
                            .getChildFile(analog::settings::companyName)
                            .getChildFile(config.pluginName)
                            .getChildFile("Presets");
    config.excludedParameterIds = globalParameterIds;
    config.excludedStateKeys = {uiScalePercentKey,
                                analog::settings::gpuAccelerationKey,
                                analog::settings::animationsKey,
                                oversampling::realtimeFactorKey,
                                oversampling::offlineFactorKey,
                                oversampling::phaseKey,
                                oversampling::offlinePhaseKey,
                                analog::abcompare::AbCompare::activeSlotKey,
                                analog::abcompare::AbCompare::comparisonKey};
    config.stateDefaults = {{trimLinkKey, defaultTrimLink}};
    config.embedded = &shell::factoryPresetFiles;
    config.factoryHistory.assign(std::begin(analog::presets::factoryPresetHistory),
                                 std::end(analog::presets::factoryPresetHistory));
    return config;
}

analog::settings::StartupDefaults builtInGlobalSettings() {
    analog::settings::StartupDefaults defaults;
    defaults.realtimeFactor = oversampling::defaultRealtimeFactor;
    defaults.offlineFactor = oversampling::defaultOfflineFactor;
    defaults.phase = oversampling::defaultPhase;
    defaults.offlinePhase = oversampling::defaultOfflinePhase;
    defaults.uiScalePercent = defaultUiScalePercent;
    defaults.gpuAcceleration = analog::settings::defaultGpuAcceleration;
    defaults.animations = analog::settings::defaultAnimations;
    return defaults;
}

// Reads the settings file if it exists; otherwise creates it from the built-in defaults.
analog::settings::StartupDefaults loadGlobalSettings() {
    auto &settings = analog::settings::UserSettings::shared();
    if (settings.file().existsAsFile()) {
        auto loaded = analog::settings::StartupDefaults::load(settings);
        return loaded;
    }
    const auto defaults = builtInGlobalSettings();
    defaults.save(settings);
    return defaults;
}

// The global options always come from the settings file, at startup and on every state load, so
// a project never brings its own. Bad or missing stored values read as the built-in default.
void applyGlobalSettings(juce::ValueTree &state) {
    const auto stored = loadGlobalSettings();
    state.setProperty(oversampling::realtimeFactorKey,
                      analog::shared::factorValue(
                          stored.realtimeFactor.value_or(oversampling::defaultRealtimeFactor)),
                      nullptr);
    state.setProperty(oversampling::offlineFactorKey,
                      analog::shared::factorValue(
                          stored.offlineFactor.value_or(oversampling::defaultOfflineFactor)),
                      nullptr);
    state.setProperty(oversampling::phaseKey,
                      oversampling::tokenOf(stored.phase.value_or(oversampling::defaultPhase)),
                      nullptr);
    state.setProperty(
        oversampling::offlinePhaseKey,
        oversampling::tokenOf(stored.offlinePhase.value_or(oversampling::defaultOfflinePhase)),
        nullptr);
    state.setProperty(uiScalePercentKey, stored.uiScalePercent.value_or(defaultUiScalePercent),
                      nullptr);
    state.setProperty(analog::settings::gpuAccelerationKey,
                      stored.gpuAcceleration.value_or(analog::settings::defaultGpuAcceleration),
                      nullptr);
    state.setProperty(analog::settings::animationsKey,
                      stored.animations.value_or(analog::settings::defaultAnimations), nullptr);
}

analog::abcompare::AbCompareConfig createAbCompareConfig() {
    analog::abcompare::AbCompareConfig config;
    config.excludedParameterIds = globalParameterIds;
    using analog::presets::PresetManager;
    config.slotStateKeys = {{trimLinkKey, defaultTrimLink},
                            {PresetManager::presetNameKey, juce::String()},
                            {PresetManager::presetPathKey, juce::String()},
                            {PresetManager::presetFactoryKey, false},
                            {PresetManager::presetValuesKey, juce::String()}};
    config.presetNameKey = PresetManager::presetNameKey;
    return config;
}

} // namespace

June16thProcessor::June16thProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      parameters_(*this, nullptr, "state", shell::createParameterLayout()),
      presets_(parameters_, createPresetConfig()),
      abCompare_(parameters_, createAbCompareConfig()) {
    for (std::size_t i = 0; i < parameterCount; ++i)
        rawValues_[i] = parameters_.getRawParameterValue(
            juce::String(parameterInfo[i].id.data(), parameterInfo[i].id.size()));
    bypassRaw_ = parameters_.getRawParameterValue(shell::bypassId);
    inTrimRaw_ = parameters_.getRawParameterValue(shell::inTrimId);
    outTrimRaw_ = parameters_.getRawParameterValue(shell::outTrimId);
    mixRaw_ = parameters_.getRawParameterValue(shell::mixId);
    parameters_.addParameterListener(shell::inTrimId, this);
    parameters_.addParameterListener(shell::outTrimId, this);
    applyGlobalSettings(parameters_.state);
    parameters_.state.addListener(this);
    refreshTrimLinkFlag();
    oversampling_.readSettings(parameters_.state);
    presets_.rescan();
    loadDefaultPreset();
    startTimer(activePollMs);
}

June16thProcessor::~June16thProcessor() {
    stopTimer();
    parameters_.state.removeListener(this);
    parameters_.removeParameterListener(shell::inTrimId, this);
    parameters_.removeParameterListener(shell::outTrimId, this);
}

// A fresh instance starts on the root-level "Default.aspreset" only (matched by relative path, so a
// Default in a subfolder is never used); a host-restored state replaces it later.
void June16thProcessor::loadDefaultPreset() {
    for (int i = 0; i < presets_.flatCount(); ++i)
        if (const auto *node = presets_.nodeAtFlatIndex(i);
            node != nullptr && !node->isFolder && node->relativePath == "Default.aspreset") {
            presets_.load(*node);
            return;
        }
}

void June16thProcessor::saveStartupDefaults() {
    analog::settings::StartupDefaults defaults;
    defaults.realtimeFactor = oversampling_.realtimeFactor();
    defaults.offlineFactor = oversampling_.offlineFactor();
    defaults.phase = oversampling_.realtimePhase();
    defaults.offlinePhase = oversampling_.offlinePhase();
    defaults.uiScalePercent =
        static_cast<int>(parameters_.state.getProperty(uiScalePercentKey, defaultUiScalePercent));
    defaults.gpuAcceleration = static_cast<bool>(parameters_.state.getProperty(
        analog::settings::gpuAccelerationKey, analog::settings::defaultGpuAcceleration));
    defaults.animations = static_cast<bool>(parameters_.state.getProperty(
        analog::settings::animationsKey, analog::settings::defaultAnimations));
    defaults.save(analog::settings::UserSettings::shared());
}

void June16thProcessor::parameterChanged(const juce::String &id, float) {
    // May run on the audio thread: atomic stores only there (wakeTimer checks the thread).
    if (id == shell::inTrimId)
        inTrimTouched_ = true;
    else if (id == shell::outTrimId)
        outTrimTouched_ = true;
    wakeTimer();
}

void June16thProcessor::valueTreePropertyChanged(juce::ValueTree &tree,
                                                 const juce::Identifier &property) {
    if (tree != parameters_.state)
        return;
    if (property == juce::Identifier(trimLinkKey)) {
        refreshTrimLinkFlag();
        wakeTimer();
    } else if (property == juce::Identifier(oversampling::realtimeFactorKey) ||
               property == juce::Identifier(oversampling::offlineFactorKey) ||
               property == juce::Identifier(oversampling::phaseKey) ||
               property == juce::Identifier(oversampling::offlinePhaseKey)) {
        oversampling_.readSettings(parameters_.state);
    }
}

void June16thProcessor::wakeTimer() {
    if (juce::MessageManager::existsAndIsCurrentThread() && getTimerInterval() != activePollMs)
        startTimer(activePollMs);
}

void June16thProcessor::refreshTrimLinkFlag() {
    const bool linked =
        static_cast<bool>(parameters_.state.getProperty(trimLinkKey, defaultTrimLink));
    if (linked && !trimLinked_.exchange(true))
        inTrimTouched_ = true; // output follows input when link is switched on
    else if (!linked)
        trimLinked_ = false;
}

bool June16thProcessor::mirrorLinkedTrims() {
    const bool inTouched = inTrimTouched_.exchange(false);
    const bool outTouched = outTrimTouched_.exchange(false);
    if (!trimLinked_.load() || (!inTouched && !outTouched))
        return inTouched || outTouched;
    const float inDb = inTrimRaw_->load();
    const float outDb = outTrimRaw_->load();
    if (std::abs(inDb + outDb) <= trimMirrorToleranceDb)
        return true;
    const bool followInput = inTouched || !outTouched;
    auto *target = parameters_.getParameter(followInput ? shell::outTrimId : shell::inTrimId);
    if (target != nullptr)
        target->setValueNotifyingHost(target->convertTo0to1(followInput ? -inDb : -outDb));
    return true;
}

void June16thProcessor::timerCallback() {
    const int interval = getTimerInterval();
    if (mirrorLinkedTrims()) {
        if (interval != activePollMs)
            startTimer(activePollMs);
    } else if (interval < idlePollMs) {
        startTimer(std::min(idlePollMs, interval + idlePollStepMs));
    }
}

juce::AudioProcessorParameter *June16thProcessor::getBypassParameter() const {
    return parameters_.getParameter(shell::bypassId);
}

bool June16thProcessor::isBusesLayoutSupported(const BusesLayout &layouts) const {
    const auto &output = layouts.getMainOutputChannelSet();
    const auto &input = layouts.getMainInputChannelSet();
    if (output == juce::AudioChannelSet::stereo())
        return input == juce::AudioChannelSet::mono() || input == output;
    return output == juce::AudioChannelSet::mono() && input == output;
}

void June16thProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    maxBlockSize_ = std::max(samplesPerBlock, 1);
    pushParametersToDevice();
    oversampling_.prepare(sampleRate, isNonRealtime());
    sentFactor_ = oversampling_.beginBlock(isNonRealtime(), 0);
    device_.setOversamplingFactor(sentFactor_);
    try {
        device_.prepare(sampleRate, maxBlockSize_, maxDeviceChannels);
        deviceReady_ = true;
    } catch (const std::exception &) {
        // A filter could not be solved at this rate: the audio passes unchanged.
        deviceReady_ = false;
    }
    dryBuffer_.setSize(maxDeviceChannels, maxBlockSize_);
    inTrim_.prepare(sampleRate, maxBlockSize_);
    inTrim_.setGainDb(inTrimRaw_->load());
    inTrim_.reset();
    outTrim_.prepare(sampleRate, maxBlockSize_);
    outTrim_.setGainDb(trimLinked_.load() ? -inTrimRaw_->load() : outTrimRaw_->load());
    outTrim_.reset();
    mix_.prepare(sampleRate, maxBlockSize_, maxDeviceChannels);
    mix_.setMix(mixRaw_->load() * 0.01f);
    mix_.reset();
    setLatencySamples(deviceReady_ ? device_.getLatencySamples() : 0);
    tailSeconds_ = deviceReady_ ? device_.getTailSamples() / sampleRate : 0.0;
    wetGain_.reset(sampleRate, bypassFadeSeconds);
    wetGain_.setCurrentAndTargetValue(bypassRaw_->load() >= 0.5f ? 0.0f : 1.0f);
}

void June16thProcessor::pushParametersToDevice() noexcept {
    for (std::size_t i = 0; i < parameterCount; ++i)
        device_.setParameter(parameterInfo[i].id, sentValues_[i] = rawValues_[i]->load());
}

void June16thProcessor::pushChangedParametersToDevice() noexcept {
    for (std::size_t i = 0; i < parameterCount; ++i)
        if (const float value = rawValues_[i]->load(); value != sentValues_[i])
            device_.setParameter(parameterInfo[i].id, sentValues_[i] = value);
}

void June16thProcessor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &) {
    const juce::ScopedNoDenormals noDenormals;
    copyMonoInputToBothOutputs(buffer);
    if (!deviceReady_)
        return;
    const int totalSamples = buffer.getNumSamples();
    pushChangedParametersToDevice();
    if (const int factor = oversampling_.beginBlock(isNonRealtime(), totalSamples);
        factor != sentFactor_)
        device_.setOversamplingFactor(sentFactor_ = factor);
    inTrim_.setGainDb(inTrimRaw_->load());
    mix_.setMix(mixRaw_->load() * 0.01f);
    wetGain_.setTargetValue(bypassRaw_->load() >= 0.5f ? 0.0f : 1.0f);
    outTrim_.setGainDb(trimLinked_.load() ? -inTrimRaw_->load() : outTrimRaw_->load());
    const int channels = std::min(buffer.getNumChannels(), maxDeviceChannels);
    // The host may exceed the block size it announced; the core accepts at most that size.
    for (int start = 0; start < totalSamples; start += maxBlockSize_)
        processChunk(buffer, start, std::min(maxBlockSize_, totalSamples - start), channels);
}

// The hardware is mono in: the core gets the same input on both channels.
void June16thProcessor::copyMonoInputToBothOutputs(
    juce::AudioBuffer<float> &buffer) const noexcept {
    if (getMainBusNumInputChannels() == 1 && getMainBusNumOutputChannels() == 2 &&
        buffer.getNumChannels() >= 2)
        buffer.copyFrom(1, 0, buffer, 0, 0, buffer.getNumSamples());
}

// The device keeps running while bypassed, so its state still follows the programme.
void June16thProcessor::processChunk(juce::AudioBuffer<float> &buffer, int start, int count,
                                     int channels) noexcept {
    float *io[maxDeviceChannels] = {};
    float *dry[maxDeviceChannels] = {};
    for (int channel = 0; channel < channels; ++channel) {
        io[channel] = buffer.getWritePointer(channel) + start;
        dry[channel] = dryBuffer_.getWritePointer(channel);
    }
    // The dry sound is heard only in bypass, while it fades, and below 100 % mix.
    if (!mix_.fullyWet() || wetGain_.isSmoothing() || wetGain_.getTargetValue() < 0.5f)
        for (int channel = 0; channel < channels; ++channel)
            std::copy_n(io[channel], count, dry[channel]);
    inTrim_.process(io, channels, count);
    device_.process(io, channels, count);
    outTrim_.process(io, channels, count);
    // No dry delay: the model has no latency and its own dry path is direct.
    mix_.process(dry, io, channels, count);
    if (!wetGain_.isSmoothing()) {
        if (wetGain_.getTargetValue() < 0.5f)
            for (int channel = 0; channel < channels; ++channel)
                std::copy_n(dry[channel], count, io[channel]);
        return;
    }
    for (int sample = 0; sample < count; ++sample) {
        const float wet = wetGain_.getNextValue();
        for (int channel = 0; channel < channels; ++channel)
            io[channel][sample] = dry[channel][sample] * (1.0f - wet) + io[channel][sample] * wet;
    }
}

OversamplingDiagnosticsView June16thProcessor::oversamplingDiagnostics() const {
    return oversampling_.view(deviceReady_.load() ? device_.getLatencySamples() : -1.0);
}

juce::AudioProcessorEditor *June16thProcessor::createEditor() {
    // JUCE destroys the editor before the processor, so capturing `this` is safe.
    auto *editor = new June16thEditor(
        *this, parameters_, [this] { return oversamplingDiagnostics(); }, &presets_, &abCompare_,
        &editorResources_);
    editor->onSaveStartupDefaults = [this] { saveStartupDefaults(); };
    return editor;
}

int June16thProcessor::getNumPrograms() { return std::max(1, presets_.embeddedCount()); }

void June16thProcessor::setCurrentProgram(int index) {
    if (!juce::MessageManager::existsAndIsCurrentThread())
        return;
    if (presets_.loadEmbedded(index))
        currentProgram_ = index;
}

const juce::String June16thProcessor::getProgramName(int index) {
    return presets_.embeddedName(index);
}

void June16thProcessor::getStateInformation(juce::MemoryBlock &destination) {
    if (juce::MessageManager::existsAndIsCurrentThread())
        abCompare_.comparisonActive();
    auto state = parameters_.copyState();
    for (const auto *key : globalStateKeys)
        state.removeProperty(key, nullptr);
    state.setProperty(stateVersionKey, stateVersion, nullptr);
    state.setProperty(pluginSlugKey, productSlug, nullptr);
    state.setProperty(pluginVersionKey, JucePlugin_VersionString, nullptr);
    if (const auto xml = state.createXml())
        copyXmlToBinary(*xml, destination);
}

void June16thProcessor::setStateInformation(const void *data, int sizeInBytes) {
    const auto xml = getXmlFromBinary(data, sizeInBytes);
    if (xml == nullptr || !xml->hasTagName(parameters_.state.getType()) ||
        xml->getStringAttribute(pluginSlugKey) != productSlug)
        return;
    if (xml->getIntAttribute(stateVersionKey, stateVersion) > stateVersion)
        return;
    auto restored = juce::ValueTree::fromXml(*xml);
    for (const auto *key : {stateVersionKey, pluginSlugKey, pluginVersionKey})
        restored.removeProperty(key, nullptr);
    // Overrides the global options older versions saved in the state. Set before replaceState so
    // the latency is read and reported once, not once per option.
    applyGlobalSettings(restored);
    // replaceState only sets parameters present in the saved state; reset first so none keep
    // Default's values.
    presets_.initialize();
    parameters_.replaceState(restored);
    if (!parameters_.state.hasProperty(trimLinkKey))
        parameters_.state.setProperty(trimLinkKey, defaultTrimLink, nullptr);
    refreshTrimLinkFlag();
    oversampling_.readSettings(parameters_.state);
    presets_.stateWasReplaced();
    abCompare_.stateWasReplaced();
}

juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter() { return new June16thProcessor(); }
