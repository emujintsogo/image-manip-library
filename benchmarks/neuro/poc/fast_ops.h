#pragma once

// Proof of concept: possible faster versions of img::Flip and img::Brightness. They
// have to give exactly the same image as the library's own. See poc_fixes.cpp.

#include "img/filters/brightness.h"
#include "img/image.h"
#include "img/pixel.h"
#include "img/types.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace poc {

// one pass: every pixel is read once and written once, straight to its mirrored place
template <img::Pixel P> img::Image<P> flip_one_pass(const img::Image<P>& src, img::Axis axis) {
    if (src.empty()) {
        return {};
    }
    img::Image<P> dst(src.width(), src.height());
    const std::size_t height = src.height();
    for (std::size_t y = 0; y < height; ++y) {
        if (axis == img::Axis::horizontal) {
            std::ranges::reverse_copy(src.row(y), dst.row(y).begin());
        } else {
            std::ranges::copy(src.row(height - 1 - y), dst.row(y).begin());
        }
    }
    return dst;
}

// vertical flip as whole-row memcpy into the new image
template <img::Pixel P> img::Image<P> flip_vertical_memcpy(const img::Image<P>& src) {
    if (src.empty()) {
        return {};
    }
    img::Image<P> dst(src.width(), src.height());
    const std::size_t height = src.height();
    const std::size_t row_bytes = src.width() * sizeof(P);
    for (std::size_t y = 0; y < height; ++y) {
        std::memcpy(dst.row(y).data(), src.row(height - 1 - y).data(), row_bytes);
    }
    return dst;
}

// 256 possible inputs per 8-bit channel, so brighten each value once, up front
struct BrightnessTable {
    std::array<std::uint8_t, 256> table{};

    explicit BrightnessTable(float amount) {
        for (std::size_t v = 0; v < table.size(); ++v) {
            table[v] = img::detail::brighten_channel(static_cast<std::uint8_t>(v), amount);
        }
    }

    template <img::BytePixel P> [[nodiscard]] P operator()(const P& p) const noexcept {
        P out = p;
        for (std::size_t c = 0; c < img::color_channels_v<P>; ++c) {
            out[c] = table[p[c]];
        }
        return out;
    }
};

} // namespace poc
