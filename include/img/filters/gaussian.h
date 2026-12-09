#pragma once

#include "img/border.h"
#include "img/filters/convolve.h"
#include "img/image.h"
#include "img/kernel.h"
#include "img/pixel.h"
#include "img/types.h"
#include "img/view.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>

namespace img {

namespace detail {

template <std::size_t Channels> struct FloatPixel {
    static_assert(Channels >= 1, "FloatPixel must have at least one channel");

    using channel_type = float;
    static constexpr std::size_t channels = Channels;

    constexpr FloatPixel() = default;

    [[nodiscard]] constexpr float& operator[](std::size_t i) noexcept {
        assert(i < channels);
        // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-constant-array-index)
        return data_[i];
    }

    [[nodiscard]] constexpr const float& operator[](std::size_t i) const noexcept {
        assert(i < channels);
        // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-constant-array-index)
        return data_[i];
    }

    constexpr bool operator==(const FloatPixel&) const = default;

private:
    std::array<float, Channels> data_{};
};

[[nodiscard]] inline std::ptrdiff_t gaussian_radius(Sigma sigma) {
    const double raw = std::ceil(3.0 * sigma.value());
    constexpr auto max_radius = std::numeric_limits<std::ptrdiff_t>::max() / 4;
    if (!std::isfinite(raw) || raw > static_cast<double>(max_radius)) {
        throw std::length_error("Gaussian sigma is too large");
    }
    return std::max<std::ptrdiff_t>(1, static_cast<std::ptrdiff_t>(raw));
}

[[nodiscard]] inline std::vector<double> gaussian_1d_weights_double(Sigma sigma) {
    const std::ptrdiff_t r = gaussian_radius(sigma);
    const auto size = static_cast<std::size_t>(2 * r + 1);
    const double two_sigma_sq = 2.0 * sigma.value() * sigma.value();

    std::vector<double> weights(size, 0.0);
    weights[static_cast<std::size_t>(r)] = 1.0;
    double sum = 1.0;

    for (std::ptrdiff_t d = 1; d <= r; ++d) {
        const auto dist = static_cast<double>(d);
        const double w = std::exp(-(dist * dist) / two_sigma_sq);
        weights[static_cast<std::size_t>(r - d)] = w;
        weights[static_cast<std::size_t>(r + d)] = w;
        sum += 2.0 * w;
    }

    for (double& w : weights) {
        w /= sum;
    }
    return weights;
}

[[nodiscard]] inline std::vector<float> gaussian_1d_weights(Sigma sigma) {
    const std::vector<double> w64 = gaussian_1d_weights_double(sigma);
    std::vector<float> w32(w64.size(), 0.0F);
    for (std::size_t i = 0; i < w64.size(); ++i) {
        w32[i] = static_cast<float>(w64[i]);
    }
    return w32;
}

} // namespace detail

[[nodiscard]] inline DynamicKernel gaussian_1d_row(Sigma sigma) {
    std::vector<float> weights = detail::gaussian_1d_weights(sigma);
    const auto width = static_cast<std::ptrdiff_t>(weights.size());
    return {width, 1, std::move(weights)};
}

[[nodiscard]] inline DynamicKernel gaussian_1d_col(Sigma sigma) {
    std::vector<float> weights = detail::gaussian_1d_weights(sigma);
    const auto height = static_cast<std::ptrdiff_t>(weights.size());
    return {1, height, std::move(weights)};
}

[[nodiscard]] inline DynamicKernel gaussian_2d(Sigma sigma) {
    const std::vector<double> w1d = detail::gaussian_1d_weights_double(sigma);
    const std::size_t k = w1d.size();
    const auto k_signed = static_cast<std::ptrdiff_t>(k);

    if (k > std::numeric_limits<std::size_t>::max() / k) {
        throw std::length_error("2D Gaussian kernel dimensions overflow size_t");
    }

    std::vector<float> w2d(k * k, 0.0F);
    double sum = 0.0;
    for (std::size_t y = 0; y < k; ++y) {
        for (std::size_t x = 0; x < k; ++x) {
            const double val = w1d[x] * w1d[y];
            sum += val;
        }
    }

    for (std::size_t y = 0; y < k; ++y) {
        for (std::size_t x = 0; x < k; ++x) {
            w2d[y * k + x] = static_cast<float>((w1d[x] * w1d[y]) / sum);
        }
    }

    return {k_signed, k_signed, std::move(w2d)};
}

template <BorderPolicy B = ClampBorder> struct GaussianBlur {
    Sigma sigma{1.0};
    B border{};

    template <Pixel P> [[nodiscard]] Image<P> operator()(ImageView<const P> src) const {
        if (src.empty()) {
            return Image<P>{};
        }

        const DynamicKernel row_kernel = gaussian_1d_row(sigma);
        const DynamicKernel col_kernel = gaussian_1d_col(sigma);

        using Intermediate = detail::FloatPixel<static_cast<std::size_t>(P::channels)>;
        const Image<Intermediate> horizontal = convolve<Intermediate>(src, row_kernel, border);
        return convolve<P>(ImageView<const Intermediate>(horizontal), col_kernel, border);
    }

    template <Pixel P> [[nodiscard]] Image<P> operator()(const Image<P>& src) const {
        return (*this)(ImageView<const P>(src));
    }
};

GaussianBlur(Sigma) -> GaussianBlur<ClampBorder>;
template <BorderPolicy B> GaussianBlur(Sigma, B) -> GaussianBlur<B>;

} // namespace img
