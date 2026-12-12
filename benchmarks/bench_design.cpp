#include "bench_common.h"
#include "virtual_baseline.h"

#include "img/filters/brightness.h"
#include "img/filters/grayscale.h"
#include "img/filters/overlay.h"
#include "img/filters/transform.h"
#include "img/pipeline.h"
#include "img/types.h"
#include "img/view.h"

#include <benchmark/benchmark.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <memory>
#include <vector>

namespace {

struct InvertOp {
    [[nodiscard]] constexpr img::RGB operator()(const img::RGB& p) const noexcept {
        return img::RGB{static_cast<std::uint8_t>(255U - p.r()),
                        static_cast<std::uint8_t>(255U - p.g()),
                        static_cast<std::uint8_t>(255U - p.b())};
    }
};

struct XorMaskOp {
    std::uint8_t mask{0x5AU};

    [[nodiscard]] constexpr img::RGB operator()(const img::RGB& p) const noexcept {
        return img::RGB{static_cast<std::uint8_t>(p.r() ^ mask),
                        static_cast<std::uint8_t>(p.g() ^ mask),
                        static_cast<std::uint8_t>(p.b() ^ mask)};
    }
};

[[nodiscard]] img::Image<img::RGB>
apply_virtual_chain(const img::Image<img::RGB>& src,
                    const std::vector<std::unique_ptr<img_bench::VirtualRgbOp>>& ops) {
    img::Image<img::RGB> dst(src.width(), src.height());
    const auto in = src.pixels();
    const auto out = dst.pixels();
    for (std::size_t i = 0; i < in.size(); ++i) {
        img::RGB px = in[i];
        for (const auto& op : ops) {
            px = op->apply(px);
        }
        out[i] = px;
    }
    return dst;
}

[[nodiscard]] std::vector<std::uint8_t> raw_scalar_flip_h(const std::uint8_t* in, std::size_t w,
                                                          std::size_t h) {
    std::vector<std::uint8_t> out(w * h * 3U);
    for (std::size_t y = 0; y < h; ++y) {
        // NOLINTBEGIN(cppcoreguidelines-pro-bounds-pointer-arithmetic)
        const std::uint8_t* src_row = in + (y * w * 3U);
        std::uint8_t* dst_row = out.data() + (y * w * 3U);
        for (std::size_t x = 0; x < w; ++x) {
            const std::size_t src_off = (w - 1U - x) * 3U;
            const std::size_t dst_off = x * 3U;
            dst_row[dst_off] = src_row[src_off];
            dst_row[dst_off + 1U] = src_row[src_off + 1U];
            dst_row[dst_off + 2U] = src_row[src_off + 2U];
        }
        // NOLINTEND(cppcoreguidelines-pro-bounds-pointer-arithmetic)
    }
    return out;
}

[[nodiscard]] std::vector<std::uint8_t> raw_scalar_flip_v(const std::uint8_t* in, std::size_t w,
                                                          std::size_t h) {
    const std::size_t row_bytes = w * 3U;
    std::vector<std::uint8_t> out(h * row_bytes);
    for (std::size_t y = 0; y < h; ++y) {
        // NOLINTBEGIN(cppcoreguidelines-pro-bounds-pointer-arithmetic)
        const std::uint8_t* src_row = in + ((h - 1U - y) * row_bytes);
        std::uint8_t* dst_row = out.data() + (y * row_bytes);
        std::memcpy(dst_row, src_row, row_bytes);
        // NOLINTEND(cppcoreguidelines-pro-bounds-pointer-arithmetic)
    }
    return out;
}

[[nodiscard]] std::vector<std::uint8_t> raw_scalar_rotate90_cw(const std::uint8_t* in,
                                                               std::size_t w, std::size_t h) {
    std::vector<std::uint8_t> out(w * h * 3U);
    for (std::size_t y = 0; y < h; ++y) {
        const std::size_t dst_x = h - 1U - y;
        for (std::size_t x = 0; x < w; ++x) {
            // NOLINTBEGIN(cppcoreguidelines-pro-bounds-pointer-arithmetic)
            const std::size_t src_off = (y * w + x) * 3U;
            const std::size_t dst_off = (x * h + dst_x) * 3U;
            out[dst_off] = in[src_off];
            out[dst_off + 1U] = in[src_off + 1U];
            out[dst_off + 2U] = in[src_off + 2U];
            // NOLINTEND(cppcoreguidelines-pro-bounds-pointer-arithmetic)
        }
    }
    return out;
}

[[nodiscard]] std::vector<std::uint8_t>
raw_scalar_brightness(const std::uint8_t* in, std::size_t pixel_count, float amount) {
    const std::size_t total_channels = pixel_count * 3U;
    std::vector<std::uint8_t> out(total_channels);
    const double delta = static_cast<double>(amount) * 255.0;
    for (std::size_t i = 0; i < total_channels; ++i) {
        // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
        const double shifted = static_cast<double>(in[i]) + delta;
        out[i] = static_cast<std::uint8_t>(std::clamp(std::round(shifted), 0.0, 255.0));
    }
    return out;
}

[[nodiscard]] std::vector<std::uint8_t> raw_scalar_grayscale(const std::uint8_t* in,
                                                             std::size_t pixel_count) {
    std::vector<std::uint8_t> out(pixel_count);
    for (std::size_t i = 0; i < pixel_count; ++i) {
        // NOLINTBEGIN(cppcoreguidelines-pro-bounds-pointer-arithmetic)
        const std::uint8_t r = in[i * 3U];
        const std::uint8_t g = in[i * 3U + 1U];
        const std::uint8_t b = in[i * 3U + 2U];
        out[i] = static_cast<std::uint8_t>(0.299 * r + 0.587 * g + 0.114 * b);
        // NOLINTEND(cppcoreguidelines-pro-bounds-pointer-arithmetic)
    }
    return out;
}

[[nodiscard]] std::vector<std::uint8_t>
raw_scalar_overlay(const std::uint8_t* in, std::size_t pixel_count, img::RGB color, float alpha) {
    std::vector<std::uint8_t> out(pixel_count * 3U);
    for (std::size_t i = 0; i < pixel_count; ++i) {
        // NOLINTBEGIN(cppcoreguidelines-pro-bounds-pointer-arithmetic)
        const std::size_t off = i * 3U;
        out[off] = static_cast<std::uint8_t>(std::lround(
            static_cast<float>(in[off]) * (1.0F - alpha) + static_cast<float>(color.r()) * alpha));
        out[off + 1U] = static_cast<std::uint8_t>(
            std::lround(static_cast<float>(in[off + 1U]) * (1.0F - alpha) +
                        static_cast<float>(color.g()) * alpha));
        out[off + 2U] = static_cast<std::uint8_t>(
            std::lround(static_cast<float>(in[off + 2U]) * (1.0F - alpha) +
                        static_cast<float>(color.b()) * alpha));
        // NOLINTEND(cppcoreguidelines-pro-bounds-pointer-arithmetic)
    }
    return out;
}

[[nodiscard]] int max_abs_diff_gray_images(const img::Image<img::Gray>& a,
                                           const img::Image<img::Gray>& b) noexcept {
    if (a.width() != b.width() || a.height() != b.height()) {
        return 255;
    }
    const auto pa = a.pixels();
    const auto pb = b.pixels();
    int max_diff = 0;
    for (std::size_t i = 0; i < pa.size(); ++i) {
        const int d = std::abs(static_cast<int>(pa[i].v()) - static_cast<int>(pb[i].v()));
        max_diff = std::max(max_diff, d);
    }
    return max_diff;
}

[[nodiscard]] std::uint64_t sum_view_channels(img::ImageView<const img::RGB> view) noexcept {
    std::uint64_t total = 0;
    for (std::ptrdiff_t y = 0; y < view.height(); ++y) {
        for (std::ptrdiff_t x = 0; x < view.width(); ++x) {
            const img::RGB& p = view(x, y);
            total += static_cast<std::uint64_t>(p.r()) + static_cast<std::uint64_t>(p.g()) +
                     static_cast<std::uint64_t>(p.b());
        }
    }
    return total;
}

void BM_Design_Fused_OverlayBright_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const auto src = img_bench::make_synthetic_rgb(w, h);
    const img::ColorOverlayFilter overlay{img_bench::kOverlayColor,
                                          img::Opacity{img_bench::kOverlayAlpha}};
    const img::Brightness bright{img_bench::kBrightnessAmount};
    const auto fused = overlay | bright;

    for (const auto _ : state) {
        static_cast<void>(_);
        auto out = src | fused;
        benchmark::DoNotOptimize(out.data());
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * static_cast<std::int64_t>(sizeof(img::RGB)) *
                            2);
}

void BM_Design_Unfused_OverlayBright_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const auto src = img_bench::make_synthetic_rgb(w, h);
    const img::ColorOverlayFilter overlay{img_bench::kOverlayColor,
                                          img::Opacity{img_bench::kOverlayAlpha}};
    const img::Brightness bright{img_bench::kBrightnessAmount};

    for (const auto _ : state) {
        static_cast<void>(_);
        auto out = (src | overlay) | bright;
        benchmark::DoNotOptimize(out.data());
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * static_cast<std::int64_t>(sizeof(img::RGB)) *
                            2);
}

void BM_Design_Virtual_OverlayBright_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const auto src = img_bench::make_synthetic_rgb(w, h);
    std::vector<std::unique_ptr<img_bench::VirtualRgbOp>> ops;
    ops.push_back(img_bench::make_virtual_overlay(img_bench::kOverlayColor,
                                                  img::Opacity{img_bench::kOverlayAlpha}));
    ops.push_back(img_bench::make_virtual_brightness(img_bench::kBrightnessAmount));

    for (const auto _ : state) {
        static_cast<void>(_);
        auto out = apply_virtual_chain(src, ops);
        benchmark::DoNotOptimize(out.data());
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * static_cast<std::int64_t>(sizeof(img::RGB)) *
                            2);
}

void BM_Design_Fused_3Stage_OverlayBrightGray_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const auto src = img_bench::make_synthetic_rgb(w, h);
    const img::ColorOverlayFilter overlay{img_bench::kOverlayColor,
                                          img::Opacity{img_bench::kOverlayAlpha}};
    const img::Brightness bright{img_bench::kBrightnessAmount};
    const img::Grayscale gray{};
    const auto fused = overlay | bright | gray;

    for (const auto _ : state) {
        static_cast<void>(_);
        auto out = src | fused;
        benchmark::DoNotOptimize(out.data());
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px *
                            static_cast<std::int64_t>(sizeof(img::RGB) + sizeof(img::Gray)));
}

void BM_Design_Unfused_3Stage_OverlayBrightGray_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const auto src = img_bench::make_synthetic_rgb(w, h);
    const img::ColorOverlayFilter overlay{img_bench::kOverlayColor,
                                          img::Opacity{img_bench::kOverlayAlpha}};
    const img::Brightness bright{img_bench::kBrightnessAmount};
    const img::Grayscale gray{};

    for (const auto _ : state) {
        static_cast<void>(_);
        auto out = ((src | overlay) | bright) | gray;
        benchmark::DoNotOptimize(out.data());
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px *
                            static_cast<std::int64_t>(sizeof(img::RGB) + sizeof(img::Gray)));
}

void BM_Design_MemBound_Fused_RGB(benchmark::State& state) {
    using img::operator|;
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const auto src = img_bench::make_synthetic_rgb(w, h);
    const auto fused = InvertOp{} | XorMaskOp{0x5AU} | InvertOp{};

    for (const auto _ : state) {
        static_cast<void>(_);
        auto out = src | fused;
        benchmark::DoNotOptimize(out.data());
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * static_cast<std::int64_t>(sizeof(img::RGB)) *
                            2);
}

void BM_Design_MemBound_Unfused_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const auto src = img_bench::make_synthetic_rgb(w, h);
    const InvertOp inv{};
    const XorMaskOp xorm{0x5AU};

    for (const auto _ : state) {
        static_cast<void>(_);
        auto out = ((src | inv) | xorm) | inv;
        benchmark::DoNotOptimize(out.data());
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * static_cast<std::int64_t>(sizeof(img::RGB)) *
                            2);
}

void BM_Design_MemBound_Virtual_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const auto src = img_bench::make_synthetic_rgb(w, h);
    std::vector<std::unique_ptr<img_bench::VirtualRgbOp>> ops;
    ops.push_back(img_bench::make_virtual_invert());
    ops.push_back(img_bench::make_virtual_xor_mask(0x5AU));
    ops.push_back(img_bench::make_virtual_invert());

    for (const auto _ : state) {
        static_cast<void>(_);
        auto out = apply_virtual_chain(src, ops);
        benchmark::DoNotOptimize(out.data());
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * static_cast<std::int64_t>(sizeof(img::RGB)) *
                            2);
}

void BM_Design_FlipH_ViewOnly_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const auto src = img_bench::make_synthetic_rgb(w, h);

    for (const auto _ : state) {
        static_cast<void>(_);
        auto view = img::flip_view(src, img::Axis::horizontal);
        benchmark::DoNotOptimize(view);
    }
}

void BM_Design_Rotate90CW_ViewOnly_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const auto src = img_bench::make_synthetic_rgb(w, h);

    for (const auto _ : state) {
        static_cast<void>(_);
        auto view = img::rotate90_view(src, img::Direction::clockwise);
        benchmark::DoNotOptimize(view);
    }
}

void BM_Design_FlipH_ViewThenRead_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const auto src = img_bench::make_synthetic_rgb(w, h);

    for (const auto _ : state) {
        static_cast<void>(_);
        const auto view = img::flip_view(src, img::Axis::horizontal);
        std::uint64_t total = sum_view_channels(view);
        benchmark::DoNotOptimize(total);
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * static_cast<std::int64_t>(sizeof(img::RGB)));
}

void BM_Design_FlipH_CopyThenRead_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const auto src = img_bench::make_synthetic_rgb(w, h);
    const img::Flip op{img::Axis::horizontal};

    for (const auto _ : state) {
        static_cast<void>(_);
        const auto copied = src | op;
        std::uint64_t total = sum_view_channels(img::ImageView<const img::RGB>(copied));
        benchmark::DoNotOptimize(total);
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * static_cast<std::int64_t>(sizeof(img::RGB)));
}

void BM_Design_Rotate90CW_ViewThenRead_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const auto src = img_bench::make_synthetic_rgb(w, h);

    for (const auto _ : state) {
        static_cast<void>(_);
        const auto view = img::rotate90_view(src, img::Direction::clockwise);
        std::uint64_t total = sum_view_channels(view);
        benchmark::DoNotOptimize(total);
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * static_cast<std::int64_t>(sizeof(img::RGB)));
}

void BM_Design_Rotate90CW_CopyThenRead_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const auto src = img_bench::make_synthetic_rgb(w, h);
    const img::Rotate90 op{img::Direction::clockwise};

    for (const auto _ : state) {
        static_cast<void>(_);
        const auto copied = src | op;
        std::uint64_t total = sum_view_channels(img::ImageView<const img::RGB>(copied));
        benchmark::DoNotOptimize(total);
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * static_cast<std::int64_t>(sizeof(img::RGB)));
}

void BM_Design_FlipH_RawPtr_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const auto src = img_bench::make_synthetic_rgb(w, h);
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    const auto* in = reinterpret_cast<const std::uint8_t*>(src.data());

    for (const auto _ : state) {
        static_cast<void>(_);
        auto out = raw_scalar_flip_h(in, w, h);
        benchmark::DoNotOptimize(out.data());
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * static_cast<std::int64_t>(sizeof(img::RGB)) *
                            2);
}

void BM_Design_FlipV_RawPtr_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const auto src = img_bench::make_synthetic_rgb(w, h);
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    const auto* in = reinterpret_cast<const std::uint8_t*>(src.data());

    for (const auto _ : state) {
        static_cast<void>(_);
        auto out = raw_scalar_flip_v(in, w, h);
        benchmark::DoNotOptimize(out.data());
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * static_cast<std::int64_t>(sizeof(img::RGB)) *
                            2);
}

void BM_Design_Rotate90CW_RawPtr_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const auto src = img_bench::make_synthetic_rgb(w, h);
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    const auto* in = reinterpret_cast<const std::uint8_t*>(src.data());

    for (const auto _ : state) {
        static_cast<void>(_);
        auto out = raw_scalar_rotate90_cw(in, w, h);
        benchmark::DoNotOptimize(out.data());
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * static_cast<std::int64_t>(sizeof(img::RGB)) *
                            2);
}

void BM_Design_Brightness_RawPtr_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const auto src = img_bench::make_synthetic_rgb(w, h);
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    const auto* in = reinterpret_cast<const std::uint8_t*>(src.data());

    for (const auto _ : state) {
        static_cast<void>(_);
        auto out = raw_scalar_brightness(in, src.size(), img_bench::kBrightnessAmount);
        benchmark::DoNotOptimize(out.data());
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * static_cast<std::int64_t>(sizeof(img::RGB)) *
                            2);
}

void BM_Design_Grayscale_RawPtr_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const auto src = img_bench::make_synthetic_rgb(w, h);
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    const auto* in = reinterpret_cast<const std::uint8_t*>(src.data());

    for (const auto _ : state) {
        static_cast<void>(_);
        auto out = raw_scalar_grayscale(in, src.size());
        benchmark::DoNotOptimize(out.data());
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px *
                            static_cast<std::int64_t>(sizeof(img::RGB) + sizeof(img::Gray)));
}

void BM_Design_Overlay_RawPtr_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const auto src = img_bench::make_synthetic_rgb(w, h);
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    const auto* in = reinterpret_cast<const std::uint8_t*>(src.data());

    for (const auto _ : state) {
        static_cast<void>(_);
        auto out =
            raw_scalar_overlay(in, src.size(), img_bench::kOverlayColor, img_bench::kOverlayAlpha);
        benchmark::DoNotOptimize(out.data());
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * static_cast<std::int64_t>(sizeof(img::RGB)) *
                            2);
}

void register_design_res(const char* name, void (*fn)(benchmark::State&),
                         benchmark::TimeUnit unit = benchmark::kMillisecond) {
    benchmark::RegisterBenchmark(name, fn)
        ->Args({1920, 1080})
        ->Args({3840, 2160})
        ->Unit(unit)
        ->UseRealTime();
}

} // namespace

namespace img_bench {

void register_design_benchmarks() {
    register_design_res("BM_Design_Fused_OverlayBright_RGB", &BM_Design_Fused_OverlayBright_RGB);
    register_design_res("BM_Design_Unfused_OverlayBright_RGB",
                        &BM_Design_Unfused_OverlayBright_RGB);
    register_design_res("BM_Design_Virtual_OverlayBright_RGB",
                        &BM_Design_Virtual_OverlayBright_RGB);

    register_design_res("BM_Design_Fused_3Stage_OverlayBrightGray_RGB",
                        &BM_Design_Fused_3Stage_OverlayBrightGray_RGB);
    register_design_res("BM_Design_Unfused_3Stage_OverlayBrightGray_RGB",
                        &BM_Design_Unfused_3Stage_OverlayBrightGray_RGB);

    register_design_res("BM_Design_MemBound_Fused_RGB", &BM_Design_MemBound_Fused_RGB);
    register_design_res("BM_Design_MemBound_Unfused_RGB", &BM_Design_MemBound_Unfused_RGB);
    register_design_res("BM_Design_MemBound_Virtual_RGB", &BM_Design_MemBound_Virtual_RGB);

    register_design_res("BM_Design_FlipH_ViewOnly_RGB", &BM_Design_FlipH_ViewOnly_RGB,
                        benchmark::kNanosecond);
    register_design_res("BM_Design_Rotate90CW_ViewOnly_RGB", &BM_Design_Rotate90CW_ViewOnly_RGB,
                        benchmark::kNanosecond);

    register_design_res("BM_Design_FlipH_ViewThenRead_RGB", &BM_Design_FlipH_ViewThenRead_RGB);
    register_design_res("BM_Design_FlipH_CopyThenRead_RGB", &BM_Design_FlipH_CopyThenRead_RGB);
    register_design_res("BM_Design_Rotate90CW_ViewThenRead_RGB",
                        &BM_Design_Rotate90CW_ViewThenRead_RGB);
    register_design_res("BM_Design_Rotate90CW_CopyThenRead_RGB",
                        &BM_Design_Rotate90CW_CopyThenRead_RGB);

    register_design_res("BM_Design_FlipH_RawPtr_RGB", &BM_Design_FlipH_RawPtr_RGB);
    register_design_res("BM_Design_FlipV_RawPtr_RGB", &BM_Design_FlipV_RawPtr_RGB);
    register_design_res("BM_Design_Rotate90CW_RawPtr_RGB", &BM_Design_Rotate90CW_RawPtr_RGB);
    register_design_res("BM_Design_Brightness_RawPtr_RGB", &BM_Design_Brightness_RawPtr_RGB);
    register_design_res("BM_Design_Grayscale_RawPtr_RGB", &BM_Design_Grayscale_RawPtr_RGB);
    register_design_res("BM_Design_Overlay_RawPtr_RGB", &BM_Design_Overlay_RawPtr_RGB);
}

bool verify_design_benchmarks() {
    using img::operator|;
    const auto src = make_synthetic_rgb(128, 96);
    bool ok = true;

    const img::ColorOverlayFilter overlay{kOverlayColor, img::Opacity{kOverlayAlpha}};
    const img::Brightness bright{kBrightnessAmount};
    const img::Grayscale gray{};

    const auto fused_2 = src | (overlay | bright);
    const auto unfused_2 = (src | overlay) | bright;
    std::vector<std::unique_ptr<VirtualRgbOp>> float_ops;
    float_ops.push_back(make_virtual_overlay(kOverlayColor, img::Opacity{kOverlayAlpha}));
    float_ops.push_back(make_virtual_brightness(kBrightnessAmount));
    const auto virt_2 = apply_virtual_chain(src, float_ops);

    if (fused_2 != unfused_2 || fused_2 != virt_2) {
        std::cerr << "[VERIFY FAIL] Overlay|Brightness fused/unfused/virtual mismatch\n";
        ok = false;
    }

    // img::Grayscale truncates a floating-point sum, so FMA contraction (-ffp-contract=fast
    // on x86-64-v3) can shift exact integer sums by 1 ULP across the truncation boundary
    // between fused and unfused loops.
    const auto fused_3 = src | (overlay | bright | gray);
    const auto unfused_3 = ((src | overlay) | bright) | gray;
    if (const int diff_3 = max_abs_diff_gray_images(fused_3, unfused_3); diff_3 > 1) {
        std::cerr << "[VERIFY FAIL] 3-stage Overlay|Brightness|Grayscale mismatch (max_diff="
                  << diff_3 << ")\n";
        ok = false;
    }

    const InvertOp inv{};
    const XorMaskOp xorm{0x5AU};
    std::vector<std::unique_ptr<VirtualRgbOp>> int_ops;
    int_ops.push_back(make_virtual_invert());
    int_ops.push_back(make_virtual_xor_mask(0x5AU));
    int_ops.push_back(make_virtual_invert());
    if ((src | (inv | xorm | inv)) != (((src | inv) | xorm) | inv) ||
        (src | (inv | xorm | inv)) != apply_virtual_chain(src, int_ops)) {
        std::cerr << "[VERIFY FAIL] MemBound integer chain mismatch\n";
        ok = false;
    }

    const auto flipped_copy = src | img::Flip{img::Axis::horizontal};
    if (img::materialize(img::flip_view(src, img::Axis::horizontal)) != flipped_copy) {
        std::cerr << "[VERIFY FAIL] FlipH view vs copy pixel mismatch\n";
        ok = false;
    }

    const auto rotated_copy = src | img::Rotate90{img::Direction::clockwise};
    if (img::materialize(img::rotate90_view(src, img::Direction::clockwise)) != rotated_copy) {
        std::cerr << "[VERIFY FAIL] Rotate90CW view vs copy pixel mismatch\n";
        ok = false;
    }

    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    const auto* raw_in = reinterpret_cast<const std::uint8_t*>(src.data());

    const auto check_raw_rgb = [&ok](const char* name, const img::Image<img::RGB>& img_out,
                                     const std::vector<std::uint8_t>& raw_out) {
        if (raw_out.size() != img_out.size() * 3U ||
            std::memcmp(img_out.data(), raw_out.data(), raw_out.size()) != 0) {
            std::cerr << "[VERIFY FAIL] " << name << " raw pointer baseline mismatch\n";
            ok = false;
        }
    };

    check_raw_rgb("FlipH", flipped_copy, raw_scalar_flip_h(raw_in, src.width(), src.height()));
    check_raw_rgb("FlipV", src | img::Flip{img::Axis::vertical},
                  raw_scalar_flip_v(raw_in, src.width(), src.height()));
    check_raw_rgb("Rotate90CW", rotated_copy,
                  raw_scalar_rotate90_cw(raw_in, src.width(), src.height()));
    check_raw_rgb("Brightness", src | bright,
                  raw_scalar_brightness(raw_in, src.size(), kBrightnessAmount));
    check_raw_rgb("Overlay", src | overlay,
                  raw_scalar_overlay(raw_in, src.size(), kOverlayColor, kOverlayAlpha));

    const auto img_gray = src | gray;
    const auto raw_gray = raw_scalar_grayscale(raw_in, src.size());
    if (raw_gray.size() != img_gray.size()) {
        std::cerr << "[VERIFY FAIL] Grayscale raw pointer baseline size mismatch\n";
        ok = false;
    } else {
        const auto gray_pixels = img_gray.pixels();
        int max_gray_diff = 0;
        for (std::size_t i = 0; i < raw_gray.size(); ++i) {
            const int d =
                std::abs(static_cast<int>(gray_pixels[i].v()) - static_cast<int>(raw_gray[i]));
            max_gray_diff = std::max(max_gray_diff, d);
        }
        if (max_gray_diff > 1) {
            std::cerr << "[VERIFY FAIL] Grayscale raw pointer baseline mismatch (max_diff="
                      << max_gray_diff << ")\n";
            ok = false;
        }
    }

    return ok;
}

} // namespace img_bench
