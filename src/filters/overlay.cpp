#include "filters/overlay.h"

#include <algorithm>
#include <cstdint>


Image ColorOverlayFilter::operator()(const Image& image, const Pixel& overlay_color, float alpha) const {
    Image output(image.width(), image.height());

    std::ranges::transform(
        image.pixels(),
        output.pixels().begin(),
        [overlay_color, alpha](const Pixel& pixel) {
            auto r = static_cast<std::uint8_t>(pixel.r * (1 - alpha) + overlay_color.r * alpha);
            auto g = static_cast<std::uint8_t>(pixel.g * (1 - alpha) + overlay_color.g * alpha);
            auto b = static_cast<std::uint8_t>(pixel.b * (1 - alpha) + overlay_color.b * alpha);

            return Pixel{r, g, b};
        }
    );

    return output;
}