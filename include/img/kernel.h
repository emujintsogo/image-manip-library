#pragma once

#include <array>
#include <cassert>
#include <concepts>
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>

namespace img {

// Compile-time 2D convolution kernel concept.
//
// - width() and height() are strictly positive odd integers.
// - radius_x() == width() / 2 and radius_y() == height() / 2.
// - k(kx, ky) returns the weight at column kx in [0, width()) and row ky in
//   [0, height()).
// - Smoothing kernels have weights summing to 1.0f; derivative kernels sum to
//   0.0f.
template <typename K>
concept Kernel2D = requires(const K& k, std::ptrdiff_t kx, std::ptrdiff_t ky) {
    { k.width() } -> std::same_as<std::ptrdiff_t>;
    { k.height() } -> std::same_as<std::ptrdiff_t>;
    { k.radius_x() } -> std::same_as<std::ptrdiff_t>;
    { k.radius_y() } -> std::same_as<std::ptrdiff_t>;
    { k(kx, ky) } -> std::convertible_to<float>;
};

template <std::size_t W, std::size_t H> class FixedKernel {
    static_assert(W > 0 && H > 0 && (W % 2 == 1) && (H % 2 == 1),
                  "FixedKernel dimensions must be positive odd integers");

public:
    constexpr FixedKernel() = default;

    constexpr explicit FixedKernel(const std::array<float, W * H>& weights) noexcept
        : weights_(weights) {}

    [[nodiscard]] constexpr std::ptrdiff_t width() const noexcept {
        return static_cast<std::ptrdiff_t>(W);
    }
    [[nodiscard]] constexpr std::ptrdiff_t height() const noexcept {
        return static_cast<std::ptrdiff_t>(H);
    }
    [[nodiscard]] constexpr std::ptrdiff_t radius_x() const noexcept {
        return static_cast<std::ptrdiff_t>(W / 2);
    }
    [[nodiscard]] constexpr std::ptrdiff_t radius_y() const noexcept {
        return static_cast<std::ptrdiff_t>(H / 2);
    }

    [[nodiscard]] constexpr float operator()(std::ptrdiff_t kx, std::ptrdiff_t ky) const noexcept {
        assert(kx >= 0 && kx < width() && ky >= 0 && ky < height());
        // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-constant-array-index)
        return weights_[static_cast<std::size_t>(ky * width() + kx)];
    }

    [[nodiscard]] constexpr float at(std::ptrdiff_t kx, std::ptrdiff_t ky) const {
        if (kx < 0 || kx >= width() || ky < 0 || ky >= height()) {
            throw std::out_of_range("Kernel coordinates out of range");
        }
        // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-constant-array-index)
        return weights_[static_cast<std::size_t>(ky * width() + kx)];
    }

    constexpr bool operator==(const FixedKernel&) const = default;

private:
    std::array<float, W * H> weights_{};
};

class DynamicKernel {
public:
    DynamicKernel(std::ptrdiff_t width, std::ptrdiff_t height, std::vector<float> weights)
        : width_(width), height_(height), weights_(std::move(weights)) {
        const std::size_t expected = validate_dimensions(width, height);
        if (weights_.size() != expected) {
            throw std::invalid_argument("DynamicKernel weight count does not match dimensions");
        }
    }

    DynamicKernel(std::ptrdiff_t width, std::ptrdiff_t height, float fill = 0.0F)
        : width_(width), height_(height), weights_(validate_dimensions(width, height), fill) {}

    [[nodiscard]] std::ptrdiff_t width() const noexcept { return width_; }
    [[nodiscard]] std::ptrdiff_t height() const noexcept { return height_; }
    [[nodiscard]] std::ptrdiff_t radius_x() const noexcept { return width_ / 2; }
    [[nodiscard]] std::ptrdiff_t radius_y() const noexcept { return height_ / 2; }

    [[nodiscard]] float operator()(std::ptrdiff_t kx, std::ptrdiff_t ky) const noexcept {
        assert(kx >= 0 && kx < width_ && ky >= 0 && ky < height_);
        return weights_[static_cast<std::size_t>(ky * width_ + kx)];
    }

    [[nodiscard]] float at(std::ptrdiff_t kx, std::ptrdiff_t ky) const {
        if (kx < 0 || kx >= width_ || ky < 0 || ky >= height_) {
            throw std::out_of_range("Kernel coordinates out of range");
        }
        return weights_[static_cast<std::size_t>(ky * width_ + kx)];
    }

    bool operator==(const DynamicKernel&) const = default;

private:
    static std::size_t validate_dimensions(std::ptrdiff_t width, std::ptrdiff_t height) {
        if (width <= 0 || height <= 0 || (width % 2 == 0) || (height % 2 == 0)) {
            throw std::invalid_argument("DynamicKernel dimensions must be positive odd integers");
        }
        const auto w = static_cast<std::size_t>(width);
        const auto h = static_cast<std::size_t>(height);
        if (w > std::numeric_limits<std::size_t>::max() / h) {
            throw std::length_error("DynamicKernel dimensions overflow size_t");
        }
        return w * h;
    }

    std::ptrdiff_t width_;
    std::ptrdiff_t height_;
    std::vector<float> weights_;
};

[[nodiscard]] constexpr FixedKernel<1, 1> identity() noexcept {
    return FixedKernel<1, 1>(std::array<float, 1>{1.0F});
}

[[nodiscard]] inline DynamicKernel box(std::ptrdiff_t n) {
    if (n <= 0 || (n % 2 == 0)) {
        throw std::invalid_argument("Box kernel size must be a positive odd integer");
    }
    const float weight = 1.0F / (static_cast<float>(n) * static_cast<float>(n));
    return DynamicKernel(n, n, weight);
}

} // namespace img
