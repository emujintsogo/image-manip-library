#pragma once

#include "image.h"

class ColorOverlayFilter {
    public:
        [[nodiscard]] Image operator()(const Image& image, const Pixel& overlay_color, float alpha) const;
};