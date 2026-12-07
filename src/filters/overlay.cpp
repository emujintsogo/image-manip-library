#include "img/filters/overlay.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace img {

ColorOverlayFilter::ColorOverlayFilter(RGB color, Opacity opacity)
    : overlay_color_(color), opacity_(opacity) {}

Image<RGB> ColorOverlayFilter::operator()(const Image<RGB>& image) const {
    if (image.empty()) {
        return {};
    }

    Image<RGB> output(image.width(), image.height());
    const float alpha = opacity_.value();

    std::ranges::transform(
        image.pixels(), output.pixels().begin(), [this, alpha](const RGB& pixel) {
            const auto blend = [alpha](std::uint8_t channel, std::uint8_t overlay_channel) {
                return static_cast<std::uint8_t>(
                    std::lround(static_cast<float>(channel) * (1.0f - alpha) +
                                static_cast<float>(overlay_channel) * alpha));
            };

            return RGB{blend(pixel.r(), overlay_color_.r()), blend(pixel.g(), overlay_color_.g()),
                       blend(pixel.b(), overlay_color_.b())};
        });

    return output;
}

} // namespace img
