#pragma once

#include "img/image.h"
#include "img/pixel.h"
#include "img/types.h"

#include <algorithm>
#include <cstddef>
#include <stdexcept>

namespace img {

struct Flip {
    Axis axis{Axis::horizontal};

    template <Pixel P> [[nodiscard]] Image<P> operator()(const Image<P>& src) const {
        Image<P> dst = src;

        switch (axis) {
        case Axis::horizontal:
            // reverse a row moves the pixel at x to width - 1 - x
            for (std::size_t y = 0; y < dst.height(); ++y) {
                std::ranges::reverse(dst.row(y));
            }
            return dst;
        case Axis::vertical: {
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

struct Rotate90 {
    Direction dir{Direction::clockwise};

    template <Pixel P> [[nodiscard]] Image<P> operator()(const Image<P>& src) const {
        const std::size_t w = src.width();
        const std::size_t h = src.height();

        switch (dir) {
        case Direction::clockwise: {
            if (src.empty()) {
                return Image<P>{};
            }
            Image<P> dst(h, w);
            for (std::size_t y = 0; y < h; ++y) {
                for (std::size_t x = 0; x < w; ++x) {
                    dst(h - 1 - y, x) = src(x, y);
                }
            }
            return dst;
        }
        case Direction::counterclockwise: {
            if (src.empty()) {
                return Image<P>{};
            }
            Image<P> dst(h, w);
            for (std::size_t y = 0; y < h; ++y) {
                for (std::size_t x = 0; x < w; ++x) {
                    dst(y, w - 1 - x) = src(x, y);
                }
            }
            return dst;
        }
        }

        throw std::invalid_argument("Unknown rotation direction");
    }
};

} // namespace img
