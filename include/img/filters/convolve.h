#pragma once

#include "img/border.h"
#include "img/image.h"
#include "img/kernel.h"
#include "img/numeric.h"
#include "img/pixel.h"
#include "img/view.h"

#include <array>
#include <cstddef>
#include <type_traits>

namespace img {

// Generic 2D spatial cross-correlation.
//
// - Computes dst(x, y) = sum_{ky=0..kh-1} sum_{kx=0..kw-1}
//     kernel(kx, ky) * src(border(x + kx - rx, w), border(y + ky - ry, h)).
//   For symmetric kernels (box, Gaussian), cross-correlation and convolution
//   are identical.
// - Reads from a non-owning ImageView<const P> and writes to a newly allocated
//   Image<OutPixel>, so neighbor reads never observe partially written outputs.
// - Accumulates each channel in float and converts once per output channel via
//   img::saturate_cast.
// - All channels are convolved uniformly; note that blurring straight-alpha
//   RGBA edges can bleed transparent RGB values unless premultiplied alpha is
//   used.
template <typename OutPixel = void, Pixel P, Kernel2D K, BorderPolicy B = ClampBorder>
    requires(std::is_void_v<OutPixel> ||
             (Pixel<OutPixel> && static_cast<std::size_t>(OutPixel::channels) ==
                                     static_cast<std::size_t>(P::channels)))
[[nodiscard]] auto convolve(ImageView<const P> src, const K& kernel, B border = B{})
    -> Image<std::conditional_t<std::is_void_v<OutPixel>, P, OutPixel>> {
    using ResultPixel = std::conditional_t<std::is_void_v<OutPixel>, P, OutPixel>;

    if (src.empty()) {
        return Image<ResultPixel>{};
    }

    const std::ptrdiff_t width = src.width();
    const std::ptrdiff_t height = src.height();
    const std::ptrdiff_t kw = kernel.width();
    const std::ptrdiff_t kh = kernel.height();
    const std::ptrdiff_t rx = kernel.radius_x();
    const std::ptrdiff_t ry = kernel.radius_y();

    Image<ResultPixel> dst(static_cast<std::size_t>(width), static_cast<std::size_t>(height));

    for (std::ptrdiff_t y = 0; y < height; ++y) {
        for (std::ptrdiff_t x = 0; x < width; ++x) {
            std::array<float, static_cast<std::size_t>(P::channels)> acc{};

            for (std::ptrdiff_t ky = 0; ky < kh; ++ky) {
                const std::ptrdiff_t sy = border(y + ky - ry, height);
                for (std::ptrdiff_t kx = 0; kx < kw; ++kx) {
                    const std::ptrdiff_t sx = border(x + kx - rx, width);
                    const auto weight = static_cast<float>(kernel(kx, ky));
                    const P& sample = src(sx, sy);
                    for (std::size_t c = 0; c < static_cast<std::size_t>(P::channels); ++c) {
                        // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-constant-array-index)
                        acc[c] += weight * static_cast<float>(sample[c]);
                    }
                }
            }

            ResultPixel out_px{};
            for (std::size_t c = 0; c < static_cast<std::size_t>(ResultPixel::channels); ++c) {
                // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-constant-array-index)
                out_px[c] = saturate_cast<typename ResultPixel::channel_type>(acc[c]);
            }
            dst(static_cast<std::size_t>(x), static_cast<std::size_t>(y)) = out_px;
        }
    }

    return dst;
}

template <typename OutPixel = void, Pixel P, Kernel2D K, BorderPolicy B = ClampBorder>
    requires(std::is_void_v<OutPixel> ||
             (Pixel<OutPixel> && static_cast<std::size_t>(OutPixel::channels) ==
                                     static_cast<std::size_t>(P::channels)))
[[nodiscard]] auto convolve(const Image<P>& src, const K& kernel, B border = B{})
    -> Image<std::conditional_t<std::is_void_v<OutPixel>, P, OutPixel>> {
    return convolve<OutPixel>(ImageView<const P>(src), kernel, border);
}

template <Kernel2D K, BorderPolicy B = ClampBorder> struct Convolve {
    K kernel;
    B border{};

    template <Pixel P> [[nodiscard]] Image<P> operator()(ImageView<const P> src) const {
        return convolve(src, kernel, border);
    }

    template <Pixel P> [[nodiscard]] Image<P> operator()(const Image<P>& src) const {
        return convolve(ImageView<const P>(src), kernel, border);
    }
};

template <Kernel2D K> Convolve(K) -> Convolve<K, ClampBorder>;
template <Kernel2D K, BorderPolicy B> Convolve(K, B) -> Convolve<K, B>;

} // namespace img
