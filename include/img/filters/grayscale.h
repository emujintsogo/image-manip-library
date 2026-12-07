#pragma once

#include "img/pixel.h"

#include <cstdint>

namespace img {

struct Grayscale {
    [[nodiscard]] constexpr Gray operator()(const RGB& pixel) const noexcept {
        const auto value = static_cast<std::uint8_t>(
            0.299 * pixel.r() + 0.587 * pixel.g() + 0.114 * pixel.b());
        return Gray{value};
    }
};

} // namespace img
