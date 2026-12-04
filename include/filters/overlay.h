#pragma once

#include "image.h"

class ColorOverlayFilter {
public:
    ColorOverlayFilter(Pixel color, float alpha);

    [[nodiscard]] Image operator()(const Image& image) const;

private:
    Pixel overlay_color_;
    float alpha_;
};