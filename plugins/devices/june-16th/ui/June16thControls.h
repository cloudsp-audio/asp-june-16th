#pragma once

#include "June16thArt.h"
#include "ui/topbar/ControlMotion.h"
#include "ui/topbar/KnobGesture.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <memory>

// A button that never presses on a right click, which is the host's menu.
class June16thPressable : public juce::Button {
  public:
    June16thPressable(const juce::String &title, const juce::AudioProcessorParameter &parameter);

    const juce::AudioProcessorParameter &hostParameter() const { return parameter_; }
    void mouseDown(const juce::MouseEvent &event) override;
    void mouseUp(const juce::MouseEvent &event) override;

  private:
    const juce::AudioProcessorParameter &parameter_;
};

// One of the three type buttons. Its toggle state is "this type is sounding".
class June16thTypeButton final : public June16thPressable {
  public:
    // index is 0, 1 or 2 for I, II and I+II.
    June16thTypeButton(June16thArt &art, int index, juce::Point<float> centre,
                       const juce::String &title, const juce::AudioProcessorParameter &parameter);

    bool hitTest(int x, int y) override;
    void paintButton(juce::Graphics &graphics, bool highlighted, bool down) override;

  private:
    juce::Rectangle<float> face() const;

    June16thArt &art_;
    const int index_;
    const juce::Point<float> centre_;
    June16thPartImage released_, pressed_;
};

// A two-position lever in a slot; up is on. A click anywhere on the slot toggles it, and a
// drag up or down switches it on or off.
class June16thSwitch final : public June16thPressable {
  public:
    June16thSwitch(June16thArt &art, juce::Point<float> slotCentre, const juce::String &title,
                   const juce::AudioProcessorParameter &parameter);

    void show(bool on);
    void paintButton(juce::Graphics &graphics, bool highlighted, bool down) override;
    void mouseDown(const juce::MouseEvent &event) override;
    void mouseDrag(const juce::MouseEvent &event) override;
    void mouseUp(const juce::MouseEvent &event) override;
    void endHold(); // ends the host gesture if the lever is still held

    // One mouse press is one host gesture; onDragTo sets the state inside it.
    std::function<void()> onDragStart, onDragEnd;
    std::function<void(bool)> onDragTo;

  private:
    June16thArt &art_;
    const juce::Point<float> offCentre_;
    June16thPartImage lever_;
    analog::topbar::ControlMotion motion_;
    bool held_ = false, dragged_ = false, startedOn_ = false;
};

// The light above a type button; it fades and takes no clicks.
class June16thLamp final : public juce::Component {
  public:
    June16thLamp(June16thArt &art, juce::Point<float> centre);

    void show(bool lit);
    void paint(juce::Graphics &graphics) override;

  private:
    June16thArt &art_;
    const juce::Point<float> centre_;
    June16thPartImage off_, on_;
    analog::topbar::ControlMotion motion_;
    bool lit_ = false;
};

// A vertical fader, 0 to 100 %; drags follow the shared knob rules and the cap follows the
// mouse one to one.
class June16thFader final : public juce::Slider {
  public:
    // top is the cap centre at 100 %.
    June16thFader(June16thArt &art, juce::Point<float> top, juce::RangedAudioParameter &parameter);
    ~June16thFader() override;

    juce::RangedAudioParameter &hostParameter() const { return parameter_; }
    bool isDragged() const { return gestureStarted_; }
    void followHost(); // shows the parameter's value

    void paint(juce::Graphics &graphics) override;
    void mouseEnter(const juce::MouseEvent &event) override;
    void mouseExit(const juce::MouseEvent &event) override;
    void mouseDown(const juce::MouseEvent &event) override;
    void mouseDrag(const juce::MouseEvent &event) override;
    void mouseUp(const juce::MouseEvent &event) override;
    void modifierKeysChanged(const juce::ModifierKeys &modifiers) override;
    void mouseWheelMove(const juce::MouseEvent &event,
                        const juce::MouseWheelDetails &wheel) override;
    // The slider's own double-click reset must not run: double-click means type-in.
    void mouseDoubleClick(const juce::MouseEvent &) override {}

    std::function<void()> onTypeIn;
    // True when the value popup should show or update, false when it should go.
    std::function<void(bool)> onReadout;

  private:
    void beginGesture(const juce::MouseEvent &event, const juce::ModifierKeys &modifiers);
    void sendToHost();
    void reportReadout(bool shown);

    June16thArt &art_;
    const juce::Point<float> top_;
    juce::RangedAudioParameter &parameter_;
    June16thPartImage cap_;
    analog::topbar::ControlMotion motion_;
    std::unique_ptr<analog::topbar::KnobGesture> gesture_;
    float shownPart_ = 0.0f; // 0 to 1
    bool gestureStarted_ = false;
    bool wheeling_ = false;
};
