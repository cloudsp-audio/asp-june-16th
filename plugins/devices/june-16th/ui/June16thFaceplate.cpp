#include "June16thFaceplate.h"

#include "ParameterLayout.h"
#include "devices/june-16th/June16thParameters.h"

#include <cmath>

namespace {

using namespace analog::june_16th;

// Centres in logical px: half the artwork's.
constexpr std::array<float, 3> typeX{240.22f, 306.22f, 372.22f};
constexpr float typeY = 143.325f;
constexpr float lampY = 90.35f;
constexpr float switchY = 139.34f;
constexpr float monoX = 98.645f;
constexpr float noiseX = 497.185f;
constexpr float gateX = 542.185f;
constexpr float mixX = 654.36f;
constexpr float widthX = 714.36f;
constexpr float faderTopY = 66.85f;

constexpr int readoutWidth = 64;
constexpr int readoutY = 243; // below the cap at its lowest
// Faders that the host moves are drawn at most 20 times a second; a drag draws at once.
constexpr double faderUpdateSeconds = 0.9 / 20.0;
constexpr double scaleEpsilon = 1.0e-4;

juce::RangedAudioParameter &findParameter(juce::AudioProcessorValueTreeState &parameters,
                                          Parameter parameter) {
    const auto id = parameterInfo[parameter].id;
    return *parameters.getParameter(juce::String(id.data(), id.size()));
}

std::unique_ptr<juce::ParameterAttachment> linkSwitch(juce::RangedAudioParameter &parameter,
                                                      June16thSwitch &lever) {
    auto link = std::make_unique<juce::ParameterAttachment>(
        parameter, [&lever](float value) { lever.show(value >= 0.5f); });
    link->sendInitialUpdate();
    auto *linked = link.get();
    lever.onClick = [linked, &lever] {
        linked->setValueAsCompleteGesture(lever.getToggleState() ? 0.0f : 1.0f);
    };
    lever.onDragStart = [linked] { linked->beginGesture(); };
    // The attachment does not call back for its own writes.
    lever.onDragTo = [linked, &lever](bool on) {
        linked->setValueAsPartOfGesture(on ? 1.0f : 0.0f);
        lever.show(on);
    };
    lever.onDragEnd = [linked] { linked->endGesture(); };
    return link;
}

} // namespace

const juce::Colour June16thFaceplate::plateColour{33, 33, 33};

// Runs while the parameter links still exist, so a lever held as the window closes can end its
// host gesture.
June16thFaceplate::~June16thFaceplate() {
    for (auto *lever : {mono_.get(), noise_.get(), gate_.get()})
        if (lever != nullptr)
            lever->endHold();
}

June16thFaceplate::June16thFaceplate(juce::AudioProcessorValueTreeState &parameters,
                                     June16thArt &art)
    : art_(art), theme_(analog::topbar::Theme::forBackplate(plateColour)),
      mode_(findParameter(parameters, chorusMode)),
      bypass_(*parameters.getParameter(shell::bypassId)), readout_(theme_) {
    setOpaque(true);
    setSize(baseWidth, baseHeight);

    auto &monoParameter = findParameter(parameters, monoInput);
    auto &noiseParameter = findParameter(parameters, Parameter::noise);
    auto &gateParameter = findParameter(parameters, noiseGate);
    mono_ = std::make_unique<June16thSwitch>(art, juce::Point<float>{monoX, switchY}, "Mono Input",
                                             monoParameter);
    addAndMakeVisible(*mono_);
    const std::array<const char *, 3> titles{"Chorus I", "Chorus II", "Chorus I+II"};
    for (std::size_t i = 0; i < types_.size(); ++i) {
        types_[i] = std::make_unique<June16thTypeButton>(
            art, static_cast<int>(i), juce::Point<float>{typeX[i], typeY}, titles[i], mode_);
        types_[i]->onClick = [this, i] { pressType(static_cast<int>(i) + 1); };
        addAndMakeVisible(*types_[i]);
    }
    noise_ = std::make_unique<June16thSwitch>(art, juce::Point<float>{noiseX, switchY}, "Noise",
                                              noiseParameter);
    addAndMakeVisible(*noise_);
    gate_ = std::make_unique<June16thSwitch>(art, juce::Point<float>{gateX, switchY}, "Noise Gate",
                                             gateParameter);
    addAndMakeVisible(*gate_);

    mix_ = std::make_unique<June16thFader>(art, juce::Point<float>{mixX, faderTopY},
                                           findParameter(parameters, Parameter::mix));
    width_ = std::make_unique<June16thFader>(art, juce::Point<float>{widthX, faderTopY},
                                             findParameter(parameters, Parameter::width));
    for (June16thFader *fader : {mix_.get(), width_.get()}) {
        fader->onTypeIn = [this, fader] { openTypeIn(*fader); };
        fader->onReadout = [this, fader](bool shown) { showReadout(*fader, shown); };
        addAndMakeVisible(*fader);
    }

    // Added after the buttons: the lit lamp's glow falls on their tops.
    for (std::size_t i = 0; i < lamps_.size(); ++i) {
        lamps_[i] = std::make_unique<June16thLamp>(art, juce::Point<float>{typeX[i], lampY});
        addAndMakeVisible(*lamps_[i]);
    }
    addChildComponent(readout_);

    linkParameters(parameters);
    faderClock_ = std::make_unique<juce::VBlankAttachment>(this, [this](double seconds) {
        if (seconds - lastFaderUpdate_ < faderUpdateSeconds)
            return;
        lastFaderUpdate_ = seconds;
        mix_->followHost();
        width_->followHost();
    });
}

void June16thFaceplate::linkParameters(juce::AudioProcessorValueTreeState &parameters) {
    const auto onChange = [this](float) { showTypes(); };
    modeLink_ = std::make_unique<juce::ParameterAttachment>(mode_, onChange);
    bypassLink_ = std::make_unique<juce::ParameterAttachment>(bypass_, onChange);
    showTypes();
    monoLink_ = linkSwitch(findParameter(parameters, monoInput), *mono_);
    noiseLink_ = linkSwitch(findParameter(parameters, Parameter::noise), *noise_);
    gateLink_ = linkSwitch(findParameter(parameters, noiseGate), *gate_);
}

// One type at most is pressed and lit; none while bypassed or while the mode is Off.
void June16thFaceplate::showTypes() {
    const int mode = juce::roundToInt(mode_.convertFrom0to1(mode_.getValue()));
    const bool bypassed = bypass_.getValue() >= 0.5f;
    for (std::size_t i = 0; i < types_.size(); ++i) {
        const bool active = !bypassed && mode == static_cast<int>(i) + 1;
        types_[i]->setToggleState(active, juce::dontSendNotification);
        lamps_[i]->show(active);
    }
}

// The attachments write only values that differ, each as one whole host gesture.
void June16thFaceplate::pressType(int mode) {
    if (types_[static_cast<std::size_t>(mode - 1)]->getToggleState()) {
        bypassLink_->setValueAsCompleteGesture(1.0f);
        return;
    }
    // Mode first, so the old type is never heard on the way out of bypass.
    modeLink_->setValueAsCompleteGesture(static_cast<float>(mode));
    bypassLink_->setValueAsCompleteGesture(0.0f);
}

const juce::AudioProcessorParameter *
June16thFaceplate::hostParameterOf(juce::Component &component) {
    if (auto *button = dynamic_cast<June16thPressable *>(&component))
        return &button->hostParameter();
    if (auto *fader = dynamic_cast<June16thFader *>(&component))
        return &fader->hostParameter();
    return nullptr;
}

juce::Rectangle<int> June16thFaceplate::readoutBoundsFor(const June16thFader &fader) {
    return {fader.getBounds().getCentreX() - readoutWidth / 2, readoutY, readoutWidth,
            analog::topbar::ValueReadout::height};
}

void June16thFaceplate::showReadout(const June16thFader &fader, bool shown) {
    if (typeIn_ != nullptr)
        return;
    if (shown)
        readout_.show(readoutBoundsFor(fader), analog::topbar::displayText(fader.hostParameter()));
    else
        readout_.hide();
}

void June16thFaceplate::openTypeIn(June16thFader &fader) {
    if (typeIn_ != nullptr)
        return;
    readout_.hide();
    auto &parameter = fader.hostParameter();
    const juce::Component::SafePointer<June16thFaceplate> self(this);
    typeIn_ = std::make_unique<analog::topbar::ValueEntryBox>(
        theme_, analog::topbar::displayText(parameter),
        [self, &parameter](bool accepted, const juce::String &text) {
            if (self == nullptr)
                return;
            if (accepted)
                analog::topbar::applyTypedText(parameter, text);
            self->closeTypeInLater();
        });
    typeIn_->setBounds(readoutBoundsFor(fader));
    addAndMakeVisible(*typeIn_);
    typeIn_->toFront(true);
    typeIn_->focusAndSelectAll();
}

void June16thFaceplate::closeTypeInLater() {
    const juce::Component::SafePointer<June16thFaceplate> self(this);
    juce::MessageManager::callAsync([self] {
        if (self != nullptr)
            self->typeIn_.reset();
    });
}

void June16thFaceplate::paint(juce::Graphics &graphics) {
    const float scale = graphics.getInternalContext().getPhysicalPixelScaleFactor();
    // Rounded up so the plate always covers the component; the overshoot is clipped.
    const auto pixels = [scale](int length) {
        return static_cast<int>(std::ceil(length * static_cast<double>(scale) - scaleEpsilon));
    };
    graphics.fillAll(plateColour);
    // Drawn 1:1 in device pixels: no resampling of the cached plate.
    const juce::Graphics::ScopedSaveState state(graphics);
    graphics.addTransform(juce::AffineTransform::scale(1.0f / scale));
    graphics.drawImageAt(art_.plate(pixels(baseWidth), pixels(baseHeight)), 0, 0);
}
