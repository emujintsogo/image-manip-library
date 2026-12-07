#pragma once

#include "img/image.h"
#include "img/pixel.h"
#include "img/types.h"

namespace img {

class ColorOverlayFilter {
public:
    ColorOverlayFilter(RGB color, Opacity opacity);

    [[nodiscard]] Image<RGB> operator()(const Image<RGB>& image) const;

private:
    RGB overlay_color_;
    Opacity opacity_;
};

} // namespace img
