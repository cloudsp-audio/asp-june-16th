#include "PluginEditor.h"

#include "LoadingData.h"

#include <algorithm>
#include <cmath>

#include "settings/AnimationState.h"
#include "settings/GpuAccelerationState.h"
#include "settings/TrimLinkProperty.h"
#include "settings/UiScaleProperty.h"
#include "ui/topbar/ControlMotion.h"
#include "ui/topbar/InputLog.h"

namespace {

// The top bar is 1000 wide; the faceplate is scaled to match.
constexpr int designWidth = 1000;
constexpr int designHeight =
    (designWidth * June16thFaceplate::baseHeight + June16thFaceplate::baseWidth / 2) /
    June16thFaceplate::baseWidth;
constexpr int barHeight = analog::topbar::metrics::barHeight;
constexpr int editorHeight = barHeight + designHeight;
constexpr int refreshHz = 4;

int sanitisedPercent(const juce::var &stored) {
    constexpr int choices[] = {75, 85, 100, 150, 200};
    if (!(stored.isInt() || stored.isInt64() || stored.isDouble()))
        return defaultUiScalePercent;
    const int percent = static_cast<int>(stored);
    int nearest = defaultUiScalePercent;
    for (const int choice : choices)
        if (std::abs(choice - percent) < std::abs(nearest - percent))
            nearest = choice;
    return nearest;
}

} // namespace

June16thEditor::June16thEditor(juce::AudioProcessor &processor,
                               juce::AudioProcessorValueTreeState &state,
                               OversamplingDiagnosticsProvider diagnostics,
                               analog::presets::PresetManager *presets,
                               analog::abcompare::AbCompare *abCompare,
                               std::unique_ptr<June16thEditorResources> *resourceHolder)
    : juce::AudioProcessorEditor(processor), apvts(state), diagnostics(std::move(diagnostics)),
      presets(presets), uiScalePercent(sanitisedPercent(
                            state.state.getProperty(uiScalePercentKey, defaultUiScalePercent))),
      gpuAcceleration(static_cast<bool>(state.state.getProperty(
          analog::settings::gpuAccelerationKey, analog::settings::defaultGpuAcceleration))),
      resources(resourceHolder != nullptr ? resourceHolder : &ownedResources) {
    if (abCompare != nullptr)
        abAdapter = std::make_unique<June16thAbAdapter>(*abCompare);
    setResizable(false, false);
    applyAnimations(storedAnimations());
    content.onPaint = [this](juce::Graphics &g) { paintContent(g); };
    content.setOpaque(true);
    content.setSize(designWidth, editorHeight);
    addAndMakeVisible(content);
    applyUiScale();

    const juce::Component::SafePointer<June16thEditor> self(this);
    placeholder = std::make_unique<LoadingPlaceholder>([self] {
        juce::MessageManager::callAsync([self] {
            if (self != nullptr)
                self->buildContent();
        });
    });
    addAndMakeVisible(*placeholder);
    placeholder->setBounds(getLocalBounds());
    // The CLAP wrapper leaves wrapperType undefined.
    const auto wrapper = processor.wrapperType;
    if (wrapper == juce::AudioProcessor::wrapperType_VST3 ||
        wrapper == juce::AudioProcessor::wrapperType_Undefined)
        earlyCover = std::make_unique<EarlyLoadingCover>(
            *this, LoadingData::loading_placeholder_bmp,
            static_cast<std::size_t>(LoadingData::loading_placeholder_bmpSize),
            wrapper == juce::AudioProcessor::wrapperType_VST3);
    analog::topbar::inputlog::attachGlobalMouseLog();
}

void June16thEditor::buildContent() {
    if (faceplate != nullptr)
        return;
    if (*resources == nullptr)
        *resources = std::make_unique<June16thEditorResources>();
    faceplate = std::make_unique<June16thFaceplate>(apvts, (*resources)->art);
    faceplate->setBounds(0, barHeight, designWidth, designHeight);
    content.addAndMakeVisible(*faceplate);

    topBar = std::make_unique<analog::topbar::TopBar>(makeBarConfig());
    topBar->setTopLeftPosition(0, 0);
    content.addAndMakeVisible(*topBar);
}

analog::topbar::TopBarConfig June16thEditor::makeBarConfig() {
    if (!diagnostics)
        diagnostics = [] { return OversamplingDiagnosticsView{}; };
    analog::topbar::TopBarConfig config{apvts};
    config.processor = getAudioProcessor();
    config.presets = presets;
    config.abSwitch = abAdapter.get();
    config.diagnostics = diagnostics;
    config.uiScalePercent = [this] { return uiScalePercent; };
    config.setUiScalePercent = [this](int percent) { setUiScalePercent(percent); };
    config.gpuAccelerationAvailable = [this] { return renderingEngineChoiceAvailable(); };
    config.gpuAcceleration = [this] { return gpuAcceleration; };
    config.setGpuAcceleration = [this](bool on) { setGpuAcceleration(on); };
    config.animations = [this] { return animations; };
    config.setAnimations = [this](bool on) { setAnimations(on); };
    config.onSaveStartupDefaults = [this] {
        if (onSaveStartupDefaults)
            onSaveStartupDefaults();
    };
    config.theme = analog::topbar::Theme::forBackplate(June16thFaceplate::plateColour);
    config.manualFileName = "ASP June-16th Chorus Manual.pdf";
    config.onlineManualUrl = "https://github.com/cloudsp-audio/asp-june-16th/blob/main/plugins/"
                             "devices/june-16th/manual/manual.md";
    config.repositoryUrl = "https://github.com/cloudsp-audio/asp-june-16th";
    config.trimLinkKey = trimLinkKey;
    config.trimLinkDefault = defaultTrimLink;
    return config;
}

June16thEditor::~June16thEditor() { stopTimer(); }

void June16thEditor::prepareForScale(double physicalScale) {
    buildContent();
    earlyCover.reset();
    placeholder.reset();
    juce::ignoreUnused(physicalScale);
}

void June16thEditor::resized() {
    if (placeholder != nullptr)
        placeholder->setBounds(getLocalBounds());
}

void June16thEditor::Content::paint(juce::Graphics &g) {
    if (onPaint)
        onPaint(g);
}

void June16thEditor::setUiScalePercent(int percent) {
    percent = sanitisedPercent(percent);
    if (percent == uiScalePercent)
        return;
    uiScalePercent = percent;
    apvts.state.setProperty(uiScalePercentKey, percent, nullptr);
    applyUiScale();
}

void June16thEditor::setGpuAcceleration(bool enabled) {
    if (enabled == gpuAcceleration)
        return;
    gpuAcceleration = enabled;
    apvts.state.setProperty(analog::settings::gpuAccelerationKey, enabled, nullptr);
    applyRenderingEngine();
}

void June16thEditor::setAnimations(bool on) {
    if (on == animations)
        return;
    apvts.state.setProperty(analog::settings::animationsKey, on, nullptr);
    applyAnimations(on);
}

bool June16thEditor::storedAnimations() const {
    return static_cast<bool>(apvts.state.getProperty(analog::settings::animationsKey,
                                                     analog::settings::defaultAnimations));
}

// Marks this editor, so it covers every faceplate and top-bar control inside
// it.
void June16thEditor::applyAnimations(bool on) {
    animations = on;
    analog::topbar::ControlMotion::setAnimationsEnabled(*this, on);
}

bool June16thEditor::renderingEngineChoiceAvailable() const {
    auto *peer = getPeer();
    return peer != nullptr && peer->getAvailableRenderingEngines().size() > 1;
}

// The engine active when a peer is first seen is the platform default.
void June16thEditor::applyRenderingEngine() {
    auto *peer = getPeer();
    if (peer == nullptr) {
        enginePeer = nullptr;
        return;
    }
    const auto engines = peer->getAvailableRenderingEngines();
    if (engines.size() < 2)
        return;
    if (peer != enginePeer) {
        enginePeer = peer;
        if (defaultEngineIndex < 0)
            defaultEngineIndex = peer->getCurrentRenderingEngine();
    }
    int target = defaultEngineIndex;
    if (!gpuAcceleration)
        for (int i = 0; i < engines.size(); ++i)
            if (engines[i].containsIgnoreCase("Software"))
                target = i;
    if (peer->getCurrentRenderingEngine() != target)
        peer->setCurrentRenderingEngine(target);
}

void June16thEditor::visibilityChanged() { updateTimer(); }

void June16thEditor::parentHierarchyChanged() {
    if (earlyCover != nullptr && getPeer() != nullptr)
        earlyCover->editorWindowCreated();
    updateTimer();
    applyRenderingEngine();
}

// JUCE's VST3 attached() asks this after the host has set its frame and before
// it creates the editor's window, which can block for a second (first-time
// DirectX set-up) before JUCE reports the size. FL Studio keeps its frame at a
// default size until that report, cropping the early cover, so the size is
// reported here first.
bool June16thEditor::wantsLayerBackedView() const {
    if (processor.wrapperType == juce::AudioProcessor::wrapperType_VST3 && getPeer() == nullptr)
        const_cast<June16thEditor *>(this)->askHostToFitEditor();
    return juce::AudioProcessorEditor::wantsLayerBackedView();
}

// The VST3 wrapper reports the editor's size to the host whenever the editor's
// bounds change; a 1 px move and back changes nothing else.
void June16thEditor::askHostToFitEditor() {
    setTopLeftPosition(0, 1);
    setTopLeftPosition(0, 0);
}

void June16thEditor::updateTimer() {
    if (isShowing())
        startTimerHz(refreshHz);
    else
        stopTimer();
}

void June16thEditor::timerCallback() {
    if (topBar != nullptr)
        topBar->refresh();
    const bool storedGpu = static_cast<bool>(apvts.state.getProperty(
        analog::settings::gpuAccelerationKey, analog::settings::defaultGpuAcceleration));
    const bool gpuChanged = storedGpu != gpuAcceleration;
    gpuAcceleration = storedGpu;
    if (gpuChanged || getPeer() != enginePeer)
        applyRenderingEngine();
    if (const bool storedOn = storedAnimations(); storedOn != animations)
        applyAnimations(storedOn);
    const int stored =
        sanitisedPercent(apvts.state.getProperty(uiScalePercentKey, defaultUiScalePercent));
    if (stored == uiScalePercent)
        return;
    uiScalePercent = stored;
    applyUiScale();
}

void June16thEditor::applyUiScale() {
    const float factor = static_cast<float>(uiScalePercent) / 100.0f;
    content.setTransform(juce::AffineTransform::scale(factor));
    setSize(juce::roundToInt(designWidth * factor), juce::roundToInt(editorHeight * factor));
}

void June16thEditor::paintContent(juce::Graphics &g) {
    if (faceplate != nullptr)
        g.fillAll(June16thFaceplate::plateColour);
}

void June16thEditor::paintOverChildren(juce::Graphics &) {
    if (faceplate == nullptr || placeholder == nullptr)
        return;
    const juce::Component::SafePointer<June16thEditor> self(this);
    juce::MessageManager::callAsync([self] {
        if (self == nullptr || self->placeholder == nullptr)
            return;
        self->earlyCover.reset();
        self->placeholder->fadeOut([self] { self->placeholder.reset(); });
    });
}
