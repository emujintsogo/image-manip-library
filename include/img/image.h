#pragma once

#include "img/pixel.h"

#include <cassert>
#include <cstddef>
#include <limits>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

namespace img {

namespace detail {

struct Extent {
    std::size_t width{0};
    std::size_t height{0};

    constexpr Extent() = default;
    constexpr Extent(std::size_t w, std::size_t h) noexcept
        : width(w), height(h) {}

    constexpr Extent(const Extent&) = default;
    constexpr Extent& operator=(const Extent&) = default;

    constexpr Extent(Extent&& other) noexcept
        : width(std::exchange(other.width, 0)),
          height(std::exchange(other.height, 0)) {}

    constexpr Extent& operator=(Extent&& other) noexcept {
        if (this != &other) {
            width = std::exchange(other.width, 0);
            height = std::exchange(other.height, 0);
        }
        return *this;
    }

    constexpr ~Extent() = default;

    constexpr bool operator==(const Extent&) const = default;
};

[[nodiscard]] inline std::size_t checked_pixel_count(std::size_t width,
                                                     std::size_t height) {
    if (width == 0 || height == 0) {
        throw std::invalid_argument("Image dimensions must be non-zero");
    }
    if (width > std::numeric_limits<std::size_t>::max() / height) {
        throw std::length_error("Image dimensions overflow size_t");
    }
    return width * height;
}

} // namespace detail

// Two-dimensional owning image container parameterized by a Pixel type P.
//
// Coordinate convention:
// - Dimensions are specified as (width, height).
// - Pixel coordinates are (x, y) with origin (0, 0) at the top-left corner,
//   x in [0, width), and y in [0, height).
// - Pixels are stored contiguously in row-major order at index = y * width + x.
template <Pixel P = RGB>
class Image {
public:
    using pixel_type = P;

    Image() = default;

    Image(std::size_t width, std::size_t height, P fill = P{})
        : extent_(width, height),
          pixels_(detail::checked_pixel_count(width, height), fill) {}

    [[nodiscard]] std::size_t width() const noexcept { return extent_.width; }
    [[nodiscard]] std::size_t height() const noexcept { return extent_.height; }
    [[nodiscard]] std::size_t size() const noexcept { return pixels_.size(); }
    [[nodiscard]] bool empty() const noexcept { return pixels_.empty(); }

    [[nodiscard]] P& at(std::size_t x, std::size_t y) {
        if (x >= extent_.width || y >= extent_.height) {
            throw std::out_of_range("Pixel coordinates out of range");
        }
        return pixels_[y * extent_.width + x];
    }

    [[nodiscard]] const P& at(std::size_t x, std::size_t y) const {
        if (x >= extent_.width || y >= extent_.height) {
            throw std::out_of_range("Pixel coordinates out of range");
        }
        return pixels_[y * extent_.width + x];
    }

    [[nodiscard]] P& operator()(std::size_t x, std::size_t y) noexcept {
        assert(x < extent_.width && y < extent_.height);
        return pixels_[y * extent_.width + x];
    }

    [[nodiscard]] const P&
    operator()(std::size_t x, std::size_t y) const noexcept {
        assert(x < extent_.width && y < extent_.height);
        return pixels_[y * extent_.width + x];
    }

    [[nodiscard]] std::span<P> row(std::size_t y) {
        if (y >= extent_.height) {
            throw std::out_of_range("Row index out of range");
        }
        return std::span<P>(pixels_).subspan(y * extent_.width, extent_.width);
    }

    [[nodiscard]] std::span<const P> row(std::size_t y) const {
        if (y >= extent_.height) {
            throw std::out_of_range("Row index out of range");
        }
        return std::span<const P>(pixels_).subspan(y * extent_.width,
                                                   extent_.width);
    }

    [[nodiscard]] std::span<P> pixels() noexcept { return pixels_; }
    [[nodiscard]] std::span<const P> pixels() const noexcept { return pixels_; }

    [[nodiscard]] P* data() noexcept { return pixels_.data(); }
    [[nodiscard]] const P* data() const noexcept { return pixels_.data(); }

    bool operator==(const Image&) const = default;

private:
    detail::Extent extent_;
    std::vector<P> pixels_;
};

} // namespace img
