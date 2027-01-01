#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <memory>

// The vector artwork, parsed once per plugin instance and shared by reopened editors. The
// backplate is rasterised once per device-pixel size. Message thread only.
class June16thArt {
  public:
    enum class Part {
        button1,
        button2,
        button3,
        button1Pressed,
        button2Pressed,
        button3Pressed,
        faderCap,
        switchLever,
        ledOff,
        ledOn,
        count
    };

    // Every item is drawn on an 80x80 logical canvas.
    static constexpr float canvasSize = 80.0f;

    June16thArt();

    // Rasterises a part at a device scale; offset is the part of a device pixel the canvas
    // origin falls on.
    juce::Image renderPart(Part part, float scale, juce::Point<float> offset) const;
    juce::Image plate(int pixelWidth, int pixelHeight);

  private:
    std::unique_ptr<juce::Drawable> backplate_;
    std::array<std::unique_ptr<juce::Drawable>, static_cast<size_t>(Part::count)> parts_;
    juce::Image plate_;
};

// One control's raster of a part, rebuilt only when the part or the device scale changes.
class June16thPartImage {
  public:
    // centre is where the canvas centre sits on the faceplate. travel moves the picture from
    // there in whole device pixels, so a moving part is never rasterised again. componentOrigin
    // is the drawing component's position on the faceplate.
    void draw(juce::Graphics &graphics, const June16thArt &art, June16thArt::Part part,
              juce::Point<float> centre, juce::Point<float> travel,
              juce::Point<int> componentOrigin, float opacity = 1.0f);

  private:
    juce::Image image_;
    June16thArt::Part part_ = June16thArt::Part::count;
    float scale_ = 0.0f;
};
