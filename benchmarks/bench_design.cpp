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
#include <cstddef>
#include <cstdint>
#include <cstdlib>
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

[[nodiscard]] img::Image<img::Gray> raw_scalar_grayscale(const img::Image<img::RGB>& src) {
    img::Image<img::Gray> dst(src.width(), src.height());
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    const auto* in = reinterpret_cast<const std::uint8_t*>(src.data());
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    auto* out = reinterpret_cast<std::uint8_t*>(dst.data());
    const std::size_t count = src.size();
    for (std::size_t i = 0; i < count; ++i) {
        // NOLINTBEGIN(cppcoreguidelines-pro-bounds-pointer-arithmetic)
        const std::uint8_t r = in[i * 3U];
        const std::uint8_t g = in[i * 3U + 1U];
        const std::uint8_t b = in[i * 3U + 2U];
        out[i] = static_cast<std::uint8_t>(0.299 * r + 0.587 * g + 0.114 * b);
        // NOLINTEND(cppcoreguidelines-pro-bounds-pointer-arithmetic)
    }
    return dst;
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

void BM_Design_Grayscale_RawPtr_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const auto src = img_bench::make_synthetic_rgb(w, h);

    for (const auto _ : state) {
        static_cast<void>(_);
        auto out = raw_scalar_grayscale(src);
        benchmark::DoNotOptimize(out.data());
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px *
                            static_cast<std::int64_t>(sizeof(img::RGB) + sizeof(img::Gray)));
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

    register_design_res("BM_Design_Grayscale_RawPtr_RGB", &BM_Design_Grayscale_RawPtr_RGB);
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

    if (const int gray_diff = max_abs_diff_gray_images(src | gray, raw_scalar_grayscale(src));
        gray_diff > 1) {
        std::cerr << "[VERIFY FAIL] Grayscale raw pointer baseline mismatch (max_diff=" << gray_diff
                  << ")\n";
        ok = false;
    }

    return ok;
}

} // namespace img_bench
