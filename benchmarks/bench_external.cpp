#include "bench_common.h"

#include "img/filters/brightness.h"
#include "img/filters/grayscale.h"
#include "img/filters/overlay.h"
#include "img/filters/transform.h"
#include "img/pipeline.h"
#include "img/types.h"
#include "img/view.h"

#include <benchmark/benchmark.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iostream>

#if IMAGE_MANIP_HAS_BOOST_GIL
#include <boost/gil.hpp>
#endif

#if IMAGE_MANIP_HAS_CIMG
// CImg is included as a SYSTEM header with cimg_display=0 and cimg_verbosity=0
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wold-style-cast"
#endif
#include "CImg.h"
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif
#endif

#if __has_include("img/filters/convolve.h")
#include "img/filters/convolve.h"
#endif

namespace {

#if IMAGE_MANIP_HAS_BOOST_GIL || IMAGE_MANIP_HAS_CIMG
void register_ext_res(const char* name, void (*fn)(benchmark::State&),
                      benchmark::TimeUnit unit = benchmark::kMillisecond) {
    benchmark::RegisterBenchmark(name, fn)
        ->Args({1920, 1080})
        ->Args({3840, 2160})
        ->Unit(unit)
        ->UseRealTime();
}
#endif

// Boost.GIL benchmarks
#if IMAGE_MANIP_HAS_BOOST_GIL

namespace gil = boost::gil;

[[nodiscard]] gil::rgb8_image_t to_gil_rgb(const img::Image<img::RGB>& src) {
    gil::rgb8_image_t dst(static_cast<std::ptrdiff_t>(src.width()),
                          static_cast<std::ptrdiff_t>(src.height()));
    const auto dst_view = gil::view(dst);
    for (std::size_t y = 0; y < src.height(); ++y) {
        const auto sy = static_cast<std::ptrdiff_t>(y);
        for (std::size_t x = 0; x < src.width(); ++x) {
            const img::RGB& p = src(x, y);
            dst_view(static_cast<std::ptrdiff_t>(x), sy) = gil::rgb8_pixel_t{p.r(), p.g(), p.b()};
        }
    }
    return dst;
}

[[nodiscard]] int max_abs_diff_gil_rgb(const img::Image<img::RGB>& a, const gil::rgb8c_view_t& b) {
    if (static_cast<std::size_t>(b.width()) != a.width() ||
        static_cast<std::size_t>(b.height()) != a.height()) {
        return -1;
    }
    int max_diff = 0;
    for (std::size_t y = 0; y < a.height(); ++y) {
        const auto sy = static_cast<std::ptrdiff_t>(y);
        for (std::size_t x = 0; x < a.width(); ++x) {
            const img::RGB& px = a(x, y);
            const auto& gpx = b(static_cast<std::ptrdiff_t>(x), sy);
            max_diff = std::max(max_diff, std::abs(static_cast<int>(px.r()) - gpx[0]));
            max_diff = std::max(max_diff, std::abs(static_cast<int>(px.g()) - gpx[1]));
            max_diff = std::max(max_diff, std::abs(static_cast<int>(px.b()) - gpx[2]));
        }
    }
    return max_diff;
}

[[nodiscard]] int max_abs_diff_gil_gray(const img::Image<img::Gray>& a,
                                        const gil::gray8c_view_t& b) {
    if (static_cast<std::size_t>(b.width()) != a.width() ||
        static_cast<std::size_t>(b.height()) != a.height()) {
        return -1;
    }
    int max_diff = 0;
    for (std::size_t y = 0; y < a.height(); ++y) {
        const auto sy = static_cast<std::ptrdiff_t>(y);
        for (std::size_t x = 0; x < a.width(); ++x) {
            const auto& gpx = b(static_cast<std::ptrdiff_t>(x), sy);
            const int diff = std::abs(static_cast<int>(a(x, y).v()) - static_cast<int>(gpx[0]));
            max_diff = std::max(max_diff, diff);
        }
    }
    return max_diff;
}

struct GilBrightnessOp {
    float amount{img_bench::kBrightnessAmount};

    [[nodiscard]] gil::rgb8_pixel_t operator()(const gil::rgb8_pixel_t& p) const noexcept {
        return {img::detail::brighten_channel(p[0], amount),
                img::detail::brighten_channel(p[1], amount),
                img::detail::brighten_channel(p[2], amount)};
    }
};

struct GilOverlayOp {
    img::RGB color{img_bench::kOverlayColor};
    float alpha{img_bench::kOverlayAlpha};

    [[nodiscard]] gil::rgb8_pixel_t operator()(const gil::rgb8_pixel_t& p) const {
        const auto blend = [a = alpha](std::uint8_t ch, std::uint8_t ov) {
            return static_cast<std::uint8_t>(
                std::lround(static_cast<float>(ch) * (1.0F - a) + static_cast<float>(ov) * a));
        };
        return {blend(p[0], color.r()), blend(p[1], color.g()), blend(p[2], color.b())};
    }
};

struct GilFusedOverlayBrightOp {
    GilOverlayOp overlay{};
    GilBrightnessOp bright{};

    [[nodiscard]] gil::rgb8_pixel_t operator()(const gil::rgb8_pixel_t& p) const {
        return bright(overlay(p));
    }
};

template <typename View>
[[nodiscard]] std::uint64_t sum_gil_view_channels(const View& view) noexcept {
    std::uint64_t total = 0;
    for (std::ptrdiff_t y = 0; y < view.height(); ++y) {
        for (std::ptrdiff_t x = 0; x < view.width(); ++x) {
            const auto& p = view(x, y);
            total += static_cast<std::uint64_t>(p[0]) + static_cast<std::uint64_t>(p[1]) +
                     static_cast<std::uint64_t>(p[2]);
        }
    }
    return total;
}

void BM_BoostGIL_FlipH_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const gil::rgb8_image_t src = to_gil_rgb(img_bench::make_synthetic_rgb(w, h));
    const auto src_view = gil::const_view(src);

    for (const auto _ : state) {
        static_cast<void>(_);
        gil::rgb8_image_t dst(src.dimensions());
        gil::copy_pixels(gil::flipped_left_right_view(src_view), gil::view(dst));
        auto* ptr = &(*gil::view(dst).begin())[0];
        benchmark::DoNotOptimize(ptr);
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * 3 * 2);
}

void BM_BoostGIL_FlipV_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const gil::rgb8_image_t src = to_gil_rgb(img_bench::make_synthetic_rgb(w, h));
    const auto src_view = gil::const_view(src);

    for (const auto _ : state) {
        static_cast<void>(_);
        gil::rgb8_image_t dst(src.dimensions());
        gil::copy_pixels(gil::flipped_up_down_view(src_view), gil::view(dst));
        auto* ptr = &(*gil::view(dst).begin())[0];
        benchmark::DoNotOptimize(ptr);
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * 3 * 2);
}

void BM_BoostGIL_Rotate90CW_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const gil::rgb8_image_t src = to_gil_rgb(img_bench::make_synthetic_rgb(w, h));
    const auto src_view = gil::const_view(src);

    for (const auto _ : state) {
        static_cast<void>(_);
        gil::rgb8_image_t dst(src.height(), src.width());
        gil::copy_pixels(gil::rotated90cw_view(src_view), gil::view(dst));
        auto* ptr = &(*gil::view(dst).begin())[0];
        benchmark::DoNotOptimize(ptr);
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * 3 * 2);
}

void BM_BoostGIL_Grayscale_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const gil::rgb8_image_t src = to_gil_rgb(img_bench::make_synthetic_rgb(w, h));
    const auto src_view = gil::const_view(src);

    for (const auto _ : state) {
        static_cast<void>(_);
        gil::gray8_image_t dst(src.dimensions());
        gil::copy_and_convert_pixels(src_view, gil::view(dst));
        auto* ptr = &(*gil::view(dst).begin())[0];
        benchmark::DoNotOptimize(ptr);
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * 4);
}

void BM_BoostGIL_Brightness_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const gil::rgb8_image_t src = to_gil_rgb(img_bench::make_synthetic_rgb(w, h));
    const auto src_view = gil::const_view(src);
    const GilBrightnessOp op{};

    for (const auto _ : state) {
        static_cast<void>(_);
        gil::rgb8_image_t dst(src.dimensions());
        gil::transform_pixels(src_view, gil::view(dst), op);
        auto* ptr = &(*gil::view(dst).begin())[0];
        benchmark::DoNotOptimize(ptr);
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * 3 * 2);
}

void BM_BoostGIL_Overlay_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const gil::rgb8_image_t src = to_gil_rgb(img_bench::make_synthetic_rgb(w, h));
    const auto src_view = gil::const_view(src);
    const GilOverlayOp op{};

    for (const auto _ : state) {
        static_cast<void>(_);
        gil::rgb8_image_t dst(src.dimensions());
        gil::transform_pixels(src_view, gil::view(dst), op);
        auto* ptr = &(*gil::view(dst).begin())[0];
        benchmark::DoNotOptimize(ptr);
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * 3 * 2);
}

void BM_BoostGIL_Fused_OverlayBright_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const gil::rgb8_image_t src = to_gil_rgb(img_bench::make_synthetic_rgb(w, h));
    const auto src_view = gil::const_view(src);
    const GilFusedOverlayBrightOp op{};

    for (const auto _ : state) {
        static_cast<void>(_);
        gil::rgb8_image_t dst(src.dimensions());
        gil::transform_pixels(src_view, gil::view(dst), op);
        auto* ptr = &(*gil::view(dst).begin())[0];
        benchmark::DoNotOptimize(ptr);
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * 3 * 2);
}

void BM_BoostGIL_FlipH_ViewOnly_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const gil::rgb8_image_t src = to_gil_rgb(img_bench::make_synthetic_rgb(w, h));
    const auto src_view = gil::const_view(src);

    for (const auto _ : state) {
        static_cast<void>(_);
        auto view = gil::flipped_left_right_view(src_view);
        benchmark::DoNotOptimize(view);
    }
}

void BM_BoostGIL_Rotate90CW_ViewOnly_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const gil::rgb8_image_t src = to_gil_rgb(img_bench::make_synthetic_rgb(w, h));
    const auto src_view = gil::const_view(src);

    for (const auto _ : state) {
        static_cast<void>(_);
        auto view = gil::rotated90cw_view(src_view);
        benchmark::DoNotOptimize(view);
    }
}

void BM_BoostGIL_FlipH_ViewThenRead_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const gil::rgb8_image_t src = to_gil_rgb(img_bench::make_synthetic_rgb(w, h));
    const auto src_view = gil::const_view(src);

    for (const auto _ : state) {
        static_cast<void>(_);
        const auto view = gil::flipped_left_right_view(src_view);
        std::uint64_t total = sum_gil_view_channels(view);
        benchmark::DoNotOptimize(total);
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * 3);
}

void BM_BoostGIL_Rotate90CW_ViewThenRead_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const gil::rgb8_image_t src = to_gil_rgb(img_bench::make_synthetic_rgb(w, h));
    const auto src_view = gil::const_view(src);

    for (const auto _ : state) {
        static_cast<void>(_);
        const auto view = gil::rotated90cw_view(src_view);
        std::uint64_t total = sum_gil_view_channels(view);
        benchmark::DoNotOptimize(total);
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * 3);
}

#endif // IMAGE_MANIP_HAS_BOOST_GIL

// CImg benchmarks
#if IMAGE_MANIP_HAS_CIMG

using CImgU8 = cimg_library::CImg<std::uint8_t>;

[[nodiscard]] CImgU8 to_cimg_rgb(const img::Image<img::RGB>& src) {
    const auto w = static_cast<unsigned int>(src.width());
    const auto h = static_cast<unsigned int>(src.height());
    CImgU8 dst(w, h, 1U, 3U);
    const std::size_t plane_size = src.size();
    auto* r_plane = dst.data(0, 0, 0, 0);
    auto* g_plane = dst.data(0, 0, 0, 1);
    auto* b_plane = dst.data(0, 0, 0, 2);
    const auto pixels = src.pixels();
    for (std::size_t i = 0; i < plane_size; ++i) {
        // NOLINTBEGIN(cppcoreguidelines-pro-bounds-pointer-arithmetic)
        r_plane[i] = pixels[i].r();
        g_plane[i] = pixels[i].g();
        b_plane[i] = pixels[i].b();
        // NOLINTEND(cppcoreguidelines-pro-bounds-pointer-arithmetic)
    }
    return dst;
}

[[nodiscard]] int max_abs_diff_cimg_rgb(const img::Image<img::RGB>& a, const CImgU8& b) {
    if (static_cast<std::size_t>(b.width()) != a.width() ||
        static_cast<std::size_t>(b.height()) != a.height() || b.spectrum() != 3) {
        return -1;
    }
    int max_diff = 0;
    for (std::size_t y = 0; y < a.height(); ++y) {
        for (std::size_t x = 0; x < a.width(); ++x) {
            const img::RGB& px = a(x, y);
            const auto ux = static_cast<unsigned int>(x);
            const auto uy = static_cast<unsigned int>(y);
            max_diff = std::max(max_diff, std::abs(static_cast<int>(px.r()) - b(ux, uy, 0, 0)));
            max_diff = std::max(max_diff, std::abs(static_cast<int>(px.g()) - b(ux, uy, 0, 1)));
            max_diff = std::max(max_diff, std::abs(static_cast<int>(px.b()) - b(ux, uy, 0, 2)));
        }
    }
    return max_diff;
}

[[nodiscard]] int max_abs_diff_cimg_gray(const img::Image<img::Gray>& a, const CImgU8& b) {
    if (static_cast<std::size_t>(b.width()) != a.width() ||
        static_cast<std::size_t>(b.height()) != a.height() || b.spectrum() != 1) {
        return -1;
    }
    int max_diff = 0;
    for (std::size_t y = 0; y < a.height(); ++y) {
        for (std::size_t x = 0; x < a.width(); ++x) {
            const int diff = std::abs(
                static_cast<int>(a(x, y).v()) -
                static_cast<int>(b(static_cast<unsigned int>(x), static_cast<unsigned int>(y))));
            max_diff = std::max(max_diff, diff);
        }
    }
    return max_diff;
}

[[nodiscard]] CImgU8 cimg_planar_grayscale(const CImgU8& src) {
    const auto w = static_cast<unsigned int>(src.width());
    const auto h = static_cast<unsigned int>(src.height());
    CImgU8 dst(w, h, 1U, 1U);
    const std::size_t count = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
    const auto* r = src.data(0, 0, 0, 0);
    const auto* g = src.data(0, 0, 0, 1);
    const auto* b = src.data(0, 0, 0, 2);
    auto* out = dst.data();
    for (std::size_t i = 0; i < count; ++i) {
        // NOLINTBEGIN(cppcoreguidelines-pro-bounds-pointer-arithmetic)
        out[i] = static_cast<std::uint8_t>(0.299 * r[i] + 0.587 * g[i] + 0.114 * b[i]);
        // NOLINTEND(cppcoreguidelines-pro-bounds-pointer-arithmetic)
    }
    return dst;
}

[[nodiscard]] CImgU8 cimg_planar_brightness(const CImgU8& src, float amount) {
    CImgU8 dst(static_cast<unsigned int>(src.width()), static_cast<unsigned int>(src.height()), 1U,
               3U);
    const std::size_t total = src.size();
    const auto* in = src.data();
    auto* out = dst.data();
    for (std::size_t i = 0; i < total; ++i) {
        // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
        out[i] = img::detail::brighten_channel(in[i], amount);
    }
    return dst;
}

[[nodiscard]] CImgU8 cimg_planar_overlay(const CImgU8& src, img::RGB color, float alpha) {
    const auto w = static_cast<unsigned int>(src.width());
    const auto h = static_cast<unsigned int>(src.height());
    CImgU8 dst(w, h, 1U, 3U);
    const std::size_t count = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
    const float inv_alpha = 1.0F - alpha;
    const std::array<float, 3> ov_terms = {
        static_cast<float>(color.r()) * alpha,
        static_cast<float>(color.g()) * alpha,
        static_cast<float>(color.b()) * alpha,
    };
    for (unsigned int c = 0; c < 3U; ++c) {
        const auto* in_plane = src.data(0, 0, 0, c);
        auto* out_plane = dst.data(0, 0, 0, c);
        const float ov = ov_terms.at(c);
        for (std::size_t i = 0; i < count; ++i) {
            // NOLINTBEGIN(cppcoreguidelines-pro-bounds-pointer-arithmetic)
            out_plane[i] = static_cast<std::uint8_t>(
                std::lround(static_cast<float>(in_plane[i]) * inv_alpha + ov));
            // NOLINTEND(cppcoreguidelines-pro-bounds-pointer-arithmetic)
        }
    }
    return dst;
}

void BM_CImg_FlipH_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const CImgU8 src = to_cimg_rgb(img_bench::make_synthetic_rgb(w, h));

    for (const auto _ : state) {
        static_cast<void>(_);
        CImgU8 dst = src.get_mirror('x');
        benchmark::DoNotOptimize(dst.data());
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * 3 * 2);
}

void BM_CImg_FlipV_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const CImgU8 src = to_cimg_rgb(img_bench::make_synthetic_rgb(w, h));

    for (const auto _ : state) {
        static_cast<void>(_);
        CImgU8 dst = src.get_mirror('y');
        benchmark::DoNotOptimize(dst.data());
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * 3 * 2);
}

void BM_CImg_Rotate90CW_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const CImgU8 src = to_cimg_rgb(img_bench::make_synthetic_rgb(w, h));

    for (const auto _ : state) {
        static_cast<void>(_);
        CImgU8 dst = src.get_rotate(90.0F);
        benchmark::DoNotOptimize(dst.data());
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * 3 * 2);
}

void BM_CImg_Grayscale_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const CImgU8 src = to_cimg_rgb(img_bench::make_synthetic_rgb(w, h));

    for (const auto _ : state) {
        static_cast<void>(_);
        CImgU8 dst = cimg_planar_grayscale(src);
        benchmark::DoNotOptimize(dst.data());
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * 4);
}

void BM_CImg_Brightness_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const CImgU8 src = to_cimg_rgb(img_bench::make_synthetic_rgb(w, h));

    for (const auto _ : state) {
        static_cast<void>(_);
        CImgU8 dst = cimg_planar_brightness(src, img_bench::kBrightnessAmount);
        benchmark::DoNotOptimize(dst.data());
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * 3 * 2);
}

void BM_CImg_Overlay_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const CImgU8 src = to_cimg_rgb(img_bench::make_synthetic_rgb(w, h));

    for (const auto _ : state) {
        static_cast<void>(_);
        CImgU8 dst = cimg_planar_overlay(src, img_bench::kOverlayColor, img_bench::kOverlayAlpha);
        benchmark::DoNotOptimize(dst.data());
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * 3 * 2);
}

#if __has_include("img/filters/convolve.h")
void BM_CImg_Convolve3x3_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const CImgU8 src = to_cimg_rgb(img_bench::make_synthetic_rgb(w, h));
    const cimg_library::CImg<float> kernel(3U, 3U, 1U, 1U, 1.0F / 9.0F);

    for (const auto _ : state) {
        static_cast<void>(_);
        CImgU8 dst = src.get_convolve(kernel);
        benchmark::DoNotOptimize(dst.data());
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * 3 * 2);
}
#endif // __has_include("img/filters/convolve.h")

#endif // IMAGE_MANIP_HAS_CIMG

} // namespace

namespace img_bench {

void register_external_benchmarks() {
#if IMAGE_MANIP_HAS_BOOST_GIL
    register_ext_res("BM_BoostGIL_FlipH_RGB", &BM_BoostGIL_FlipH_RGB);
    register_ext_res("BM_BoostGIL_FlipV_RGB", &BM_BoostGIL_FlipV_RGB);
    register_ext_res("BM_BoostGIL_Rotate90CW_RGB", &BM_BoostGIL_Rotate90CW_RGB);
    register_ext_res("BM_BoostGIL_Grayscale_RGB", &BM_BoostGIL_Grayscale_RGB);
    register_ext_res("BM_BoostGIL_Brightness_RGB", &BM_BoostGIL_Brightness_RGB);
    register_ext_res("BM_BoostGIL_Overlay_RGB", &BM_BoostGIL_Overlay_RGB);
    register_ext_res("BM_BoostGIL_Fused_OverlayBright_RGB", &BM_BoostGIL_Fused_OverlayBright_RGB);

    register_ext_res("BM_BoostGIL_FlipH_ViewOnly_RGB", &BM_BoostGIL_FlipH_ViewOnly_RGB,
                     benchmark::kNanosecond);
    register_ext_res("BM_BoostGIL_Rotate90CW_ViewOnly_RGB", &BM_BoostGIL_Rotate90CW_ViewOnly_RGB,
                     benchmark::kNanosecond);
    register_ext_res("BM_BoostGIL_FlipH_ViewThenRead_RGB", &BM_BoostGIL_FlipH_ViewThenRead_RGB);
    register_ext_res("BM_BoostGIL_Rotate90CW_ViewThenRead_RGB",
                     &BM_BoostGIL_Rotate90CW_ViewThenRead_RGB);
#endif

#if IMAGE_MANIP_HAS_CIMG
    register_ext_res("BM_CImg_FlipH_RGB", &BM_CImg_FlipH_RGB);
    register_ext_res("BM_CImg_FlipV_RGB", &BM_CImg_FlipV_RGB);
    register_ext_res("BM_CImg_Rotate90CW_RGB", &BM_CImg_Rotate90CW_RGB);
    register_ext_res("BM_CImg_Grayscale_RGB", &BM_CImg_Grayscale_RGB);
    register_ext_res("BM_CImg_Brightness_RGB", &BM_CImg_Brightness_RGB);
    register_ext_res("BM_CImg_Overlay_RGB", &BM_CImg_Overlay_RGB);
#if __has_include("img/filters/convolve.h")
    register_ext_res("BM_CImg_Convolve3x3_RGB", &BM_CImg_Convolve3x3_RGB);
#endif
#endif
}

bool verify_external_benchmarks() {
    bool ok = true;

#if IMAGE_MANIP_HAS_BOOST_GIL || IMAGE_MANIP_HAS_CIMG
    const auto rgb = make_synthetic_rgb(128, 96);
    const auto img_flip_h = rgb | img::Flip{img::Axis::horizontal};
    const auto img_flip_v = rgb | img::Flip{img::Axis::vertical};
    const auto img_rot90 = rgb | img::Rotate90{img::Direction::clockwise};
    const auto img_gray = rgb | img::Grayscale{};
    const auto img_bright = rgb | img::Brightness{kBrightnessAmount};
    const img::ColorOverlayFilter overlay{kOverlayColor, img::Opacity{kOverlayAlpha}};
    const auto img_overlay = rgb | overlay;
    const auto img_fused = rgb | (overlay | img::Brightness{kBrightnessAmount});

    const auto check = [&ok](const char* name, int diff, int tol) {
        if (diff < 0 || diff > tol) {
            std::cerr << "[VERIFY FAIL] " << name << ": max_abs_diff=" << diff << " (limit " << tol
                      << ")\n";
            ok = false;
        }
    };
#endif

#if IMAGE_MANIP_HAS_BOOST_GIL
    {
        const gil::rgb8_image_t src = to_gil_rgb(rgb);
        const auto src_view = gil::const_view(src);

        {
            gil::rgb8_image_t dst(src.dimensions());
            gil::copy_pixels(gil::flipped_left_right_view(src_view), gil::view(dst));
            check("BoostGIL_FlipH_RGB", max_abs_diff_gil_rgb(img_flip_h, gil::const_view(dst)), 0);
        }
        {
            gil::rgb8_image_t dst(src.dimensions());
            gil::copy_pixels(gil::flipped_up_down_view(src_view), gil::view(dst));
            check("BoostGIL_FlipV_RGB", max_abs_diff_gil_rgb(img_flip_v, gil::const_view(dst)), 0);
        }
        {
            gil::rgb8_image_t dst(src.height(), src.width());
            gil::copy_pixels(gil::rotated90cw_view(src_view), gil::view(dst));
            check("BoostGIL_Rotate90CW_RGB", max_abs_diff_gil_rgb(img_rot90, gil::const_view(dst)),
                  0);
        }
        {
            gil::gray8_image_t dst(src.dimensions());
            gil::copy_and_convert_pixels(src_view, gil::view(dst));
            check("BoostGIL_Grayscale_RGB", max_abs_diff_gil_gray(img_gray, gil::const_view(dst)),
                  2);
        }
        {
            gil::rgb8_image_t dst(src.dimensions());
            gil::transform_pixels(src_view, gil::view(dst), GilBrightnessOp{});
            check("BoostGIL_Brightness_RGB", max_abs_diff_gil_rgb(img_bright, gil::const_view(dst)),
                  0);
        }
        {
            gil::rgb8_image_t dst(src.dimensions());
            gil::transform_pixels(src_view, gil::view(dst), GilOverlayOp{});
            check("BoostGIL_Overlay_RGB", max_abs_diff_gil_rgb(img_overlay, gil::const_view(dst)),
                  0);
        }
        {
            gil::rgb8_image_t dst(src.dimensions());
            gil::transform_pixels(src_view, gil::view(dst), GilFusedOverlayBrightOp{});
            check("BoostGIL_Fused_OverlayBright_RGB",
                  max_abs_diff_gil_rgb(img_fused, gil::const_view(dst)), 0);
        }

        const auto sum_img = [](const img::Image<img::RGB>& im) {
            std::uint64_t total = 0;
            for (const auto& p : im.pixels()) {
                total += static_cast<std::uint64_t>(p.r()) + static_cast<std::uint64_t>(p.g()) +
                         static_cast<std::uint64_t>(p.b());
            }
            return total;
        };
        if (sum_gil_view_channels(gil::flipped_left_right_view(src_view)) != sum_img(img_flip_h)) {
            std::cerr << "[VERIFY FAIL] BoostGIL_FlipH view checksum mismatch\n";
            ok = false;
        }
        if (sum_gil_view_channels(gil::rotated90cw_view(src_view)) != sum_img(img_rot90)) {
            std::cerr << "[VERIFY FAIL] BoostGIL_Rotate90CW view checksum mismatch\n";
            ok = false;
        }
    }
#endif

#if IMAGE_MANIP_HAS_CIMG
    {
        const CImgU8 src = to_cimg_rgb(rgb);
        check("CImg_FlipH_RGB", max_abs_diff_cimg_rgb(img_flip_h, src.get_mirror('x')), 0);
        check("CImg_FlipV_RGB", max_abs_diff_cimg_rgb(img_flip_v, src.get_mirror('y')), 0);
        check("CImg_Rotate90CW_RGB", max_abs_diff_cimg_rgb(img_rot90, src.get_rotate(90.0F)), 0);
        check("CImg_Grayscale_RGB", max_abs_diff_cimg_gray(img_gray, cimg_planar_grayscale(src)),
              1);
        check("CImg_Brightness_RGB",
              max_abs_diff_cimg_rgb(img_bright, cimg_planar_brightness(src, kBrightnessAmount)), 0);
        check("CImg_Overlay_RGB",
              max_abs_diff_cimg_rgb(img_overlay,
                                    cimg_planar_overlay(src, kOverlayColor, kOverlayAlpha)),
              0);
    }
#endif

    return ok;
}

} // namespace img_bench
