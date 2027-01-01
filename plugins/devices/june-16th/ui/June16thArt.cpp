#include "June16thArt.h"

#include "June16thArtData.h"

#include <cmath>

namespace {

constexpr float partViewBox = 320.0f;
constexpr float plateViewWidth = 2000.0f;
constexpr float plateViewHeight = 552.0f;

std::unique_ptr<juce::Drawable> parse(const char *data, int size) {
    auto drawable = juce::Drawable::createFromImageData(data, static_cast<size_t>(size));
    jassert(drawable != nullptr);
    return drawable;
}

} // namespace

June16thArt::June16thArt() {
    using namespace June16thArtData;
    backplate_ = parse(backplate_svg, backplate_svgSize);
    // In the order of Part.
    parts_ = {parse(button1_svg, button1_svgSize),
              parse(button2_svg, button2_svgSize),
              parse(button3_svg, button3_svgSize),
              parse(button1_pressed_svg, button1_pressed_svgSize),
              parse(button2_pressed_svg, button2_pressed_svgSize),
              parse(button3_pressed_svg, button3_pressed_svgSize),
              parse(Fader_svg, Fader_svgSize),
              parse(switch_svg, switch_svgSize),
              parse(led_off_svg, led_off_svgSize),
              parse(led_on_svg, led_on_svgSize)};
}

juce::Image June16thArt::renderPart(Part part, float scale, juce::Point<float> offset) const {
    // One spare pixel for the offset.
    const int size = static_cast<int>(std::ceil(canvasSize * scale)) + 1;
    juce::Image image(juce::Image::ARGB, size, size, true);
    if (const auto &drawable = parts_[static_cast<size_t>(part)]) {
        juce::Graphics graphics(image);
        drawable->draw(graphics, 1.0f,
                       juce::AffineTransform::scale(canvasSize * scale / partViewBox)
                           .translated(offset.x, offset.y));
    }
    return image;
}

juce::Image June16thArt::plate(int pixelWidth, int pixelHeight) {
    if (plate_.getWidth() != pixelWidth || plate_.getHeight() != pixelHeight) {
        // The platform's native image type: Direct2D cannot draw a plain software image
        // reliably.
        plate_ = juce::Image(juce::Image::ARGB, pixelWidth, pixelHeight, true);
        if (backplate_ != nullptr) {
            juce::Graphics graphics(plate_);
            backplate_->draw(
                graphics, 1.0f,
                juce::AffineTransform::scale(static_cast<float>(pixelWidth) / plateViewWidth,
                                             static_cast<float>(pixelHeight) / plateViewHeight));
        }
    }
    return plate_;
}

void June16thPartImage::draw(juce::Graphics &graphics, const June16thArt &art,
                             June16thArt::Part part, juce::Point<float> centre,
                             juce::Point<float> travel, juce::Point<int> componentOrigin,
                             float opacity) {
    const float scale = graphics.getInternalContext().getPhysicalPixelScaleFactor();
    const auto corner =
        (centre - juce::Point<float>(June16thArt::canvasSize, June16thArt::canvasSize) * 0.5f) *
        scale;
    const juce::Point<float> whole(std::floor(corner.x), std::floor(corner.y));
    if (image_.isNull() || part != part_ || scale != scale_) {
        image_ = art.renderPart(part, scale, corner - whole);
        part_ = part;
        scale_ = scale;
    }
    const auto origin = componentOrigin.toFloat() * scale;
    const juce::Graphics::ScopedSaveState state(graphics);
    graphics.setOpacity(opacity);
    graphics.drawImageTransformed(image_, juce::AffineTransform::translation(
                                              whole.x + std::round(travel.x * scale) - origin.x,
                                              whole.y + std::round(travel.y * scale) - origin.y)
                                              .scaled(1.0f / scale));
}
