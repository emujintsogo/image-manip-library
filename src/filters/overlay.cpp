#include "filters/overlay.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>

ColorOverlayFilter::ColorOverlayFilter(Pixel color, float alpha)
    : overlay_color_(color), alpha_(alpha) {
    if (!std::isfinite(alpha_) || alpha_ < 0.0f || alpha_ > 1.0f) {
        throw std::invalid_argument("Alpha must be between 0 and 1");
    }
}

Image ColorOverlayFilter::operator()(const Image& image) const {
    Image output(image.width(), image.height());

    std::ranges::transform(
        image.pixels(),
        output.pixels().begin(),
        [this](const Pixel& pixel) {
            auto r = static_cast<std::uint8_t>(
                std::lround(pixel.r * (1.0f - alpha_) + overlay_color_.r * alpha_)
            );

            auto g = static_cast<std::uint8_t>(
                std::lround(pixel.g * (1.0f - alpha_) + overlay_color_.g * alpha_)
            );

            auto b = static_cast<std::uint8_t>(
                std::lround(pixel.b * (1.0f - alpha_) + overlay_color_.b * alpha_)
            );

            return Pixel{r, g, b};
        }
    );

    return output;
}