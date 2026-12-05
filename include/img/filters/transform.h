#pragma once

#include "img/image.h"
#include "img/pixel.h"

#include <algorithm>
#include <cstddef>
#include <stdexcept>

namespace img {

enum class Axis {
    Horizontal, // left-to-right: (x, y) -> (width - 1 - x, y)
    Vertical,   // top-to-bottom: (x, y) -> (x, height - 1 - y)
};

struct Flip {
    Axis axis;

    template <Pixel P>
    [[nodiscard]] Image<P> operator()(const Image<P>& src) const {
        Image<P> dst = src;

        switch (axis) {
        case Axis::Horizontal:
            // reverse a row moves the pixel at x to width - 1 - x
            for (std::size_t y = 0; y < dst.height(); ++y) {
                std::ranges::reverse(dst.row(y));
            }
            return dst;
        case Axis::Vertical: {
            // swap row y with row height - 1 - y; an odd middle row stays put
            const std::size_t height = dst.height();
            for (std::size_t y = 0; y < height / 2; ++y) {
                std::ranges::swap_ranges(dst.row(y), dst.row(height - 1 - y));
            }
            return dst;
        }
        }

        throw std::invalid_argument("Unknown flip axis");
    }
};

}
