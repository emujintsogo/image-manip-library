#pragma once

#include "img/pixel.h"
#include "img/types.h"

#include <cmath>
#include <cstdint>

namespace img {

class ColorOverlayFilter {
public:
    ColorOverlayFilter(RGB color, Opacity opacity) : overlay_color_{color}, opacity_{opacity} {}

    [[nodiscard]] RGB operator()(const RGB& pixel) const {
        const float alpha = opacity_.value();
        const auto blend = [alpha](std::uint8_t channel, std::uint8_t overlay_channel) {
            return static_cast<std::uint8_t>(
                std::lround(static_cast<float>(channel) * (1.0f - alpha) +
                            static_cast<float>(overlay_channel) * alpha));
        };

        return RGB{blend(pixel.r(), overlay_color_.r()), blend(pixel.g(), overlay_color_.g()),
                   blend(pixel.b(), overlay_color_.b())};
    }

private:
    RGB overlay_color_;
    Opacity opacity_;
};

} // namespace img
