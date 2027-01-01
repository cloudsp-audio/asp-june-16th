#include "June16thControls.h"

#include <cmath>
#include <utility>

namespace {

// Logical px on the 1000x276 faceplate.
constexpr float buttonFace = 66.25f;
constexpr float switchSlotWidth = 25.0f;
constexpr float switchSlotHeight = 45.0f;
constexpr float leverOffDrop = 9.5f;
constexpr float leverTravel = 19.0f;
constexpr float faderTravel = 150.0f;
constexpr float faderHitWidth = 48.0f;
constexpr double faderLines = 10.0; // printed intervals: one Shift step each
constexpr double faderWheelSteps = 100.0;
constexpr int leverDragThresholdPx = 6;

juce::Rectangle<int> canvasAround(juce::Point<float> centre) {
    return juce::Rectangle<float>(June16thArt::canvasSize, June16thArt::canvasSize)
        .withCentre(centre)
        .getSmallestIntegerContainer();
}

double percentOf(const juce::RangedAudioParameter &parameter, float part) {
    return static_cast<double>(parameter.convertFrom0to1(part));
}

// The shared gesture spans its full range in pixelsForFullRange; the mouse distance is
// stretched so the fader's travel spans it instead.
float gestureY(float y) {
    return y * static_cast<float>(analog::topbar::KnobGesture::pixelsForFullRange) / faderTravel;
}

} // namespace

June16thPressable::June16thPressable(const juce::String &title,
                                     const juce::AudioProcessorParameter &parameter)
    : juce::Button({}), parameter_(parameter) {
    setTitle(title);
    setToggleable(true);
    setMouseClickGrabsKeyboardFocus(false);
}

void June16thPressable::mouseDown(const juce::MouseEvent &event) {
    if (!event.mods.isPopupMenu())
        juce::Button::mouseDown(event);
}

void June16thPressable::mouseUp(const juce::MouseEvent &event) {
    if (!event.mods.isPopupMenu())
        juce::Button::mouseUp(event);
}

June16thTypeButton::June16thTypeButton(June16thArt &art, int index, juce::Point<float> centre,
                                       const juce::String &title,
                                       const juce::AudioProcessorParameter &parameter)
    : June16thPressable(title, parameter), art_(art), index_(index), centre_(centre) {
    setBounds(canvasAround(centre));
}

juce::Rectangle<float> June16thTypeButton::face() const {
    return juce::Rectangle<float>(buttonFace, buttonFace)
        .withCentre(centre_ - getPosition().toFloat());
}

bool June16thTypeButton::hitTest(int x, int y) {
    return face().contains(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f);
}

void June16thTypeButton::paintButton(juce::Graphics &graphics, bool, bool) {
    using Part = June16thArt::Part;
    const bool pressed = getToggleState();
    const auto first = pressed ? Part::button1Pressed : Part::button1;
    (pressed ? pressed_ : released_)
        .draw(graphics, art_, static_cast<Part>(static_cast<int>(first) + index_), centre_, {},
              getPosition());
}

June16thSwitch::June16thSwitch(June16thArt &art, juce::Point<float> slotCentre,
                               const juce::String &title,
                               const juce::AudioProcessorParameter &parameter)
    : June16thPressable(title, parameter), art_(art),
      offCentre_(slotCentre.translated(0.0f, leverOffDrop)),
      motion_(*this, parameter.getValue() >= 0.5f ? 1.0 : 0.0) {
    setBounds(juce::Rectangle<float>(switchSlotWidth, switchSlotHeight)
                  .withCentre(slotCentre)
                  .getSmallestIntegerContainer());
    setToggleState(parameter.getValue() >= 0.5f, juce::dontSendNotification);
}

void June16thSwitch::show(bool on) {
    setToggleState(on, juce::dontSendNotification);
    motion_.followStepped(on ? 1.0 : 0.0);
    repaint();
}

void June16thSwitch::paintButton(juce::Graphics &graphics, bool, bool) {
    const auto position = static_cast<float>(motion_.drawn(getToggleState() ? 1.0 : 0.0));
    lever_.draw(graphics, art_, June16thArt::Part::switchLever, offCentre_,
                {0.0f, -leverTravel * position}, getPosition());
}

void June16thSwitch::mouseDown(const juce::MouseEvent &event) {
    held_ = !event.mods.isPopupMenu();
    if (!held_)
        return;
    dragged_ = false;
    startedOn_ = getToggleState();
    if (onDragStart)
        onDragStart();
}

// Up is on, down is off, measured from where the drag started.
void June16thSwitch::mouseDrag(const juce::MouseEvent &event) {
    if (!held_)
        return;
    const int movedDown = event.getDistanceFromDragStartY();
    if (std::abs(movedDown) > leverDragThresholdPx)
        dragged_ = true;
    if (!dragged_)
        return;
    bool on = startedOn_;
    if (movedDown < -leverDragThresholdPx)
        on = true;
    else if (movedDown > leverDragThresholdPx)
        on = false;
    if (onDragTo)
        onDragTo(on);
}

void June16thSwitch::mouseUp(const juce::MouseEvent &event) {
    if (!held_)
        return;
    if (!dragged_ && event.getDistanceFromDragStart() <= leverDragThresholdPx && onDragTo)
        onDragTo(!startedOn_);
    endHold();
}

void June16thSwitch::endHold() {
    if (!std::exchange(held_, false))
        return;
    if (onDragEnd)
        onDragEnd();
}

June16thLamp::June16thLamp(June16thArt &art, juce::Point<float> centre)
    : art_(art), centre_(centre), motion_(*this, 0.0) {
    setBounds(canvasAround(centre));
    setInterceptsMouseClicks(false, false);
    setAccessible(false);
}

void June16thLamp::show(bool lit) {
    lit_ = lit;
    motion_.fadeTo(lit ? 1.0 : 0.0);
    repaint();
}

// At rest exactly one lamp image is drawn; mid-fade the lit one is laid over the dark one.
void June16thLamp::paint(juce::Graphics &graphics) {
    const auto lit = static_cast<float>(motion_.drawn(lit_ ? 1.0 : 0.0));
    if (lit < 1.0f)
        off_.draw(graphics, art_, June16thArt::Part::ledOff, centre_, {}, getPosition());
    if (lit > 0.0f)
        on_.draw(graphics, art_, June16thArt::Part::ledOn, centre_, {}, getPosition(), lit);
}

June16thFader::June16thFader(June16thArt &art, juce::Point<float> top,
                             juce::RangedAudioParameter &parameter)
    : juce::Slider(juce::Slider::LinearVertical, juce::Slider::NoTextBox), art_(art), top_(top),
      parameter_(parameter), motion_(*this, percentOf(parameter, parameter.getValue())),
      shownPart_(parameter.getValue()) {
    setWantsKeyboardFocus(true);
    setMouseClickGrabsKeyboardFocus(false);
    setTitle(parameter.getName(64));
    const auto &range = parameter.getNormalisableRange();
    setRange(range.start, range.end, range.interval);
    setValue(percentOf(parameter, shownPart_), juce::dontSendNotification);
    onDragStart = [this] { parameter_.beginChangeGesture(); };
    onDragEnd = [this] { parameter_.endChangeGesture(); };
    onValueChange = [this] { sendToHost(); };
    setBounds(juce::Rectangle<float>(faderHitWidth, faderTravel + faderHitWidth)
                  .withCentre(top.translated(0.0f, faderTravel * 0.5f))
                  .getSmallestIntegerContainer());
}

// The window can close mid-drag; a gesture left open would keep the host writing automation.
June16thFader::~June16thFader() {
    if (gestureStarted_)
        parameter_.endChangeGesture();
}

// Only a live drag or the wheel is the user's hand; every other jump glides.
void June16thFader::sendToHost() {
    const float part = parameter_.convertTo0to1(static_cast<float>(getValue()));
    if (part != parameter_.getValue())
        parameter_.setValueNotifyingHost(part);
    shownPart_ = parameter_.getValue();
    const bool handDrag = gestureStarted_ && gesture_ != nullptr && !gesture_->holdsDefault();
    motion_.followContinuous(getValue(), getMaximum() - getMinimum(), handDrag || wheeling_);
    reportReadout(isMouseOver() || gestureStarted_);
}

void June16thFader::followHost() {
    const float part = parameter_.getValue();
    if (part == shownPart_)
        return;
    shownPart_ = part;
    setValue(percentOf(parameter_, part), juce::dontSendNotification);
    motion_.followContinuous(getValue(), getMaximum() - getMinimum(), false);
    repaint();
    if (isMouseOver())
        reportReadout(true);
}

void June16thFader::reportReadout(bool shown) {
    if (onReadout)
        onReadout(shown);
}

void June16thFader::paint(juce::Graphics &graphics) {
    const auto shown = motion_.drawn(getValue());
    const auto drop = faderTravel * static_cast<float>(1.0 - valueToProportionOfLength(shown));
    cap_.draw(graphics, art_, June16thArt::Part::faderCap, top_, {0.0f, drop}, getPosition());
}

void June16thFader::mouseEnter(const juce::MouseEvent &) { reportReadout(true); }

void June16thFader::mouseExit(const juce::MouseEvent &) {
    if (!gestureStarted_)
        reportReadout(false);
}

void June16thFader::mouseDown(const juce::MouseEvent &event) {
    if (event.mods.isPopupMenu())
        return;
    if (event.getNumberOfClicks() > 1) {
        if (onTypeIn)
            onTypeIn();
        return;
    }
    gesture_ = std::make_unique<analog::topbar::KnobGesture>(
        analog::topbar::KnobGesture::Config{getMinimum(), getMaximum(),
                                            percentOf(parameter_, parameter_.getDefaultValue()),
                                            (getMaximum() - getMinimum()) / faderLines},
        event.mods);
    gestureStarted_ = false;
}

void June16thFader::mouseDrag(const juce::MouseEvent &event) {
    if (gesture_ == nullptr)
        return;
    const auto modifiers = analog::topbar::KnobGesture::liveModifiers();
    if (!gestureStarted_) {
        if (!event.mouseWasDraggedSinceMouseDown())
            return;
        beginGesture(event, modifiers);
    }
    setValue(gesture_->drag(gestureY(event.position.y), modifiers), juce::sendNotificationSync);
}

void June16thFader::mouseUp(const juce::MouseEvent &event) {
    if (gesture_ == nullptr)
        return;
    if (!gestureStarted_ && gesture_->isResetClick(event.mods))
        beginGesture(event, event.mods.withFlags(juce::ModifierKeys::altModifier));
    if (gestureStarted_)
        parameter_.endChangeGesture();
    gesture_.reset();
    gestureStarted_ = false;
    if (!isMouseOver())
        reportReadout(false);
}

void June16thFader::modifierKeysChanged(const juce::ModifierKeys &modifiers) {
    if (gesture_ != nullptr && gestureStarted_)
        setValue(gesture_->refresh(modifiers), juce::sendNotificationSync);
}

void June16thFader::beginGesture(const juce::MouseEvent &event,
                                 const juce::ModifierKeys &modifiers) {
    gestureStarted_ = true;
    parameter_.beginChangeGesture();
    const float y = gestureY(static_cast<float>(event.getMouseDownY()));
    setValue(gesture_->begin(getValue(), y, modifiers), juce::sendNotificationSync);
}

void June16thFader::mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &wheel) {
    if (wheel.deltaY == 0.0f || gesture_ != nullptr)
        return;
    const double direction = (wheel.deltaY > 0.0f) != wheel.isReversed ? 1.0 : -1.0;
    const juce::ScopedValueSetter<bool> byWheel(wheeling_, true);
    parameter_.beginChangeGesture();
    setValue(getValue() + direction * (getMaximum() - getMinimum()) / faderWheelSteps,
             juce::sendNotificationSync);
    parameter_.endChangeGesture();
}
