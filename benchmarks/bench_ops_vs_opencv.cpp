#include "bench_common.h"

#include "img/filters/brightness.h"
#include "img/filters/grayscale.h"
#include "img/filters/overlay.h"
#include "img/filters/transform.h"
#include "img/pipeline.h"
#include "img/types.h"

#include <benchmark/benchmark.h>

#include <cstddef>
#include <cstdint>
#include <iostream>

#if IMAGE_MANIP_HAS_OPENCV
#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>
#endif

namespace {

// img:: operations (RGB 8-bit)

void BM_Img_FlipH_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const auto src = img_bench::make_synthetic_rgb(w, h);
    const img::Flip op{img::Axis::horizontal};

    for (const auto _ : state) {
        static_cast<void>(_);
        auto out = src | op;
        benchmark::DoNotOptimize(out.data());
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * static_cast<std::int64_t>(sizeof(img::RGB)) *
                            2);
}

void BM_Img_FlipV_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const auto src = img_bench::make_synthetic_rgb(w, h);
    const img::Flip op{img::Axis::vertical};

    for (const auto _ : state) {
        static_cast<void>(_);
        auto out = src | op;
        benchmark::DoNotOptimize(out.data());
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * static_cast<std::int64_t>(sizeof(img::RGB)) *
                            2);
}

void BM_Img_Rotate90CW_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const auto src = img_bench::make_synthetic_rgb(w, h);
    const img::Rotate90 op{img::Direction::clockwise};

    for (const auto _ : state) {
        static_cast<void>(_);
        auto out = src | op;
        benchmark::DoNotOptimize(out.data());
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * static_cast<std::int64_t>(sizeof(img::RGB)) *
                            2);
}

void BM_Img_Brightness_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const auto src = img_bench::make_synthetic_rgb(w, h);
    const img::Brightness op{img_bench::kBrightnessAmount};

    for (const auto _ : state) {
        static_cast<void>(_);
        auto out = src | op;
        benchmark::DoNotOptimize(out.data());
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * static_cast<std::int64_t>(sizeof(img::RGB)) *
                            2);
}

void BM_Img_Grayscale_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const auto src = img_bench::make_synthetic_rgb(w, h);
    const img::Grayscale op{};

    for (const auto _ : state) {
        static_cast<void>(_);
        auto out = src | op;
        benchmark::DoNotOptimize(out.data());
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px *
                            static_cast<std::int64_t>(sizeof(img::RGB) + sizeof(img::Gray)));
}

void BM_Img_Overlay_RGB(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const auto src = img_bench::make_synthetic_rgb(w, h);
    const img::ColorOverlayFilter op{img_bench::kOverlayColor,
                                     img::Opacity{img_bench::kOverlayAlpha}};

    for (const auto _ : state) {
        static_cast<void>(_);
        auto out = src | op;
        benchmark::DoNotOptimize(out.data());
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * static_cast<std::int64_t>(sizeof(img::RGB)) *
                            2);
}

// img:: operations (Gray16)

void BM_Img_FlipH_Gray16(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const auto src = img_bench::make_synthetic_gray16(w, h);
    const img::Flip op{img::Axis::horizontal};

    for (const auto _ : state) {
        static_cast<void>(_);
        auto out = src | op;
        benchmark::DoNotOptimize(out.data());
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px *
                            static_cast<std::int64_t>(sizeof(img::Gray16)) * 2);
}

void BM_Img_Rotate90CW_Gray16(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const auto src = img_bench::make_synthetic_gray16(w, h);
    const img::Rotate90 op{img::Direction::clockwise};

    for (const auto _ : state) {
        static_cast<void>(_);
        auto out = src | op;
        benchmark::DoNotOptimize(out.data());
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px *
                            static_cast<std::int64_t>(sizeof(img::Gray16)) * 2);
}

void BM_Img_Brightness_Gray16(benchmark::State& state) {
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const auto src = img_bench::make_synthetic_gray16(w, h);
    const img::Brightness op{img_bench::kBrightnessAmount};

    for (const auto _ : state) {
        static_cast<void>(_);
        auto out = src | op;
        benchmark::DoNotOptimize(out.data());
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px *
                            static_cast<std::int64_t>(sizeof(img::Gray16)) * 2);
}

// OpenCV comparison benchmarks

#if IMAGE_MANIP_HAS_OPENCV

void set_opencv_threads(bool single_threaded) {
    cv::setNumThreads(single_threaded ? 1 : img_bench::default_opencv_threads());
}

template <bool SingleThreaded> void BM_OpenCV_FlipH_RGB(benchmark::State& state) {
    set_opencv_threads(SingleThreaded);
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const cv::Mat src = img_bench::to_cv_mat(img_bench::make_synthetic_rgb(w, h));

    for (const auto _ : state) {
        static_cast<void>(_);
        cv::Mat dst;
        cv::flip(src, dst, 1);
        benchmark::DoNotOptimize(dst.data);
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * 3 * 2);
}

template <bool SingleThreaded> void BM_OpenCV_FlipV_RGB(benchmark::State& state) {
    set_opencv_threads(SingleThreaded);
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const cv::Mat src = img_bench::to_cv_mat(img_bench::make_synthetic_rgb(w, h));

    for (const auto _ : state) {
        static_cast<void>(_);
        cv::Mat dst;
        cv::flip(src, dst, 0);
        benchmark::DoNotOptimize(dst.data);
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * 3 * 2);
}

template <bool SingleThreaded> void BM_OpenCV_Rotate90CW_RGB(benchmark::State& state) {
    set_opencv_threads(SingleThreaded);
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const cv::Mat src = img_bench::to_cv_mat(img_bench::make_synthetic_rgb(w, h));

    for (const auto _ : state) {
        static_cast<void>(_);
        cv::Mat dst;
        cv::rotate(src, dst, cv::ROTATE_90_CLOCKWISE);
        benchmark::DoNotOptimize(dst.data);
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * 3 * 2);
}

template <bool SingleThreaded> void BM_OpenCV_Brightness_RGB(benchmark::State& state) {
    set_opencv_threads(SingleThreaded);
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const cv::Mat src = img_bench::to_cv_mat(img_bench::make_synthetic_rgb(w, h));
    const double delta = static_cast<double>(img_bench::kBrightnessAmount) * 255.0;

    for (const auto _ : state) {
        static_cast<void>(_);
        cv::Mat dst;
        src.convertTo(dst, -1, 1.0, delta);
        benchmark::DoNotOptimize(dst.data);
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * 3 * 2);
}

template <bool SingleThreaded> void BM_OpenCV_Grayscale_RGB(benchmark::State& state) {
    set_opencv_threads(SingleThreaded);
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const cv::Mat src = img_bench::to_cv_mat(img_bench::make_synthetic_rgb(w, h));

    for (const auto _ : state) {
        static_cast<void>(_);
        cv::Mat dst;
        cv::cvtColor(src, dst, cv::COLOR_RGB2GRAY);
        benchmark::DoNotOptimize(dst.data);
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * 4);
}

template <bool SingleThreaded> void BM_OpenCV_Overlay_RGB(benchmark::State& state) {
    set_opencv_threads(SingleThreaded);
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const cv::Mat src = img_bench::to_cv_mat(img_bench::make_synthetic_rgb(w, h));
    const cv::Mat tint(src.rows, src.cols, CV_8UC3,
                       cv::Scalar(img_bench::kOverlayColor.r(), img_bench::kOverlayColor.g(),
                                  img_bench::kOverlayColor.b()));
    const auto alpha = static_cast<double>(img_bench::kOverlayAlpha);

    for (const auto _ : state) {
        static_cast<void>(_);
        cv::Mat dst;
        cv::addWeighted(src, 1.0 - alpha, tint, alpha, 0.0, dst);
        benchmark::DoNotOptimize(dst.data);
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * 3 * 3);
}

template <bool SingleThreaded> void BM_OpenCV_FlipH_Gray16(benchmark::State& state) {
    set_opencv_threads(SingleThreaded);
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const cv::Mat src = img_bench::to_cv_mat(img_bench::make_synthetic_gray16(w, h));

    for (const auto _ : state) {
        static_cast<void>(_);
        cv::Mat dst;
        cv::flip(src, dst, 1);
        benchmark::DoNotOptimize(dst.data);
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * 2 * 2);
}

template <bool SingleThreaded> void BM_OpenCV_Rotate90CW_Gray16(benchmark::State& state) {
    set_opencv_threads(SingleThreaded);
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const cv::Mat src = img_bench::to_cv_mat(img_bench::make_synthetic_gray16(w, h));

    for (const auto _ : state) {
        static_cast<void>(_);
        cv::Mat dst;
        cv::rotate(src, dst, cv::ROTATE_90_CLOCKWISE);
        benchmark::DoNotOptimize(dst.data);
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * 2 * 2);
}

template <bool SingleThreaded> void BM_OpenCV_Brightness_Gray16(benchmark::State& state) {
    set_opencv_threads(SingleThreaded);
    const auto w = static_cast<std::size_t>(state.range(0));
    const auto h = static_cast<std::size_t>(state.range(1));
    const cv::Mat src = img_bench::to_cv_mat(img_bench::make_synthetic_gray16(w, h));
    const double delta = static_cast<double>(img_bench::kBrightnessAmount) * 65535.0;

    for (const auto _ : state) {
        static_cast<void>(_);
        cv::Mat dst;
        src.convertTo(dst, -1, 1.0, delta);
        benchmark::DoNotOptimize(dst.data);
        benchmark::ClobberMemory();
    }

    const std::int64_t px = state.range(0) * state.range(1);
    state.SetItemsProcessed(state.iterations() * px);
    state.SetBytesProcessed(state.iterations() * px * 2 * 2);
}

#endif // IMAGE_MANIP_HAS_OPENCV

void register_res_bench(const char* name, void (*fn)(benchmark::State&)) {
    benchmark::RegisterBenchmark(name, fn)
        ->Args({1920, 1080})
        ->Args({3840, 2160})
        ->Unit(benchmark::kMillisecond)
        ->UseRealTime();
}

} // namespace

namespace img_bench {

void register_ops_vs_opencv_benchmarks() {
    register_res_bench("BM_Img_FlipH_RGB", &BM_Img_FlipH_RGB);
    register_res_bench("BM_Img_FlipV_RGB", &BM_Img_FlipV_RGB);
    register_res_bench("BM_Img_Rotate90CW_RGB", &BM_Img_Rotate90CW_RGB);
    register_res_bench("BM_Img_Brightness_RGB", &BM_Img_Brightness_RGB);
    register_res_bench("BM_Img_Grayscale_RGB", &BM_Img_Grayscale_RGB);
    register_res_bench("BM_Img_Overlay_RGB", &BM_Img_Overlay_RGB);

    register_res_bench("BM_Img_FlipH_Gray16", &BM_Img_FlipH_Gray16);
    register_res_bench("BM_Img_Rotate90CW_Gray16", &BM_Img_Rotate90CW_Gray16);
    register_res_bench("BM_Img_Brightness_Gray16", &BM_Img_Brightness_Gray16);

#if IMAGE_MANIP_HAS_OPENCV
    register_res_bench("BM_OpenCV_1T_FlipH_RGB", &BM_OpenCV_FlipH_RGB<true>);
    register_res_bench("BM_OpenCV_MT_FlipH_RGB", &BM_OpenCV_FlipH_RGB<false>);
    register_res_bench("BM_OpenCV_1T_FlipV_RGB", &BM_OpenCV_FlipV_RGB<true>);
    register_res_bench("BM_OpenCV_MT_FlipV_RGB", &BM_OpenCV_FlipV_RGB<false>);
    register_res_bench("BM_OpenCV_1T_Rotate90CW_RGB", &BM_OpenCV_Rotate90CW_RGB<true>);
    register_res_bench("BM_OpenCV_MT_Rotate90CW_RGB", &BM_OpenCV_Rotate90CW_RGB<false>);
    register_res_bench("BM_OpenCV_1T_Brightness_RGB", &BM_OpenCV_Brightness_RGB<true>);
    register_res_bench("BM_OpenCV_MT_Brightness_RGB", &BM_OpenCV_Brightness_RGB<false>);
    register_res_bench("BM_OpenCV_1T_Grayscale_RGB", &BM_OpenCV_Grayscale_RGB<true>);
    register_res_bench("BM_OpenCV_MT_Grayscale_RGB", &BM_OpenCV_Grayscale_RGB<false>);
    register_res_bench("BM_OpenCV_1T_Overlay_RGB", &BM_OpenCV_Overlay_RGB<true>);
    register_res_bench("BM_OpenCV_MT_Overlay_RGB", &BM_OpenCV_Overlay_RGB<false>);

    register_res_bench("BM_OpenCV_1T_FlipH_Gray16", &BM_OpenCV_FlipH_Gray16<true>);
    register_res_bench("BM_OpenCV_MT_FlipH_Gray16", &BM_OpenCV_FlipH_Gray16<false>);
    register_res_bench("BM_OpenCV_1T_Rotate90CW_Gray16", &BM_OpenCV_Rotate90CW_Gray16<true>);
    register_res_bench("BM_OpenCV_MT_Rotate90CW_Gray16", &BM_OpenCV_Rotate90CW_Gray16<false>);
    register_res_bench("BM_OpenCV_1T_Brightness_Gray16", &BM_OpenCV_Brightness_Gray16<true>);
    register_res_bench("BM_OpenCV_MT_Brightness_Gray16", &BM_OpenCV_Brightness_Gray16<false>);
#endif
}

bool verify_ops_vs_opencv() {
#if !IMAGE_MANIP_HAS_OPENCV
    return true;
#else
    const int saved_threads = default_opencv_threads();
    cv::setNumThreads(1);
    const auto rgb = make_synthetic_rgb(128, 96);
    const auto g16 = make_synthetic_gray16(128, 96);
    const cv::Mat cv_rgb = to_cv_mat(rgb);
    const cv::Mat cv_g16 = to_cv_mat(g16);

    bool ok = true;
    const auto check = [&ok](const char* name, int diff, int tol) {
        if (diff < 0 || diff > tol) {
            std::cerr << "[VERIFY FAIL] " << name << ": max_abs_diff=" << diff << " (limit " << tol
                      << ")\n";
            ok = false;
        }
    };

    {
        cv::Mat dst;
        cv::flip(cv_rgb, dst, 1);
        check("FlipH_RGB", max_abs_diff_rgb(rgb | img::Flip{img::Axis::horizontal}, dst), 0);
    }
    {
        cv::Mat dst;
        cv::flip(cv_rgb, dst, 0);
        check("FlipV_RGB", max_abs_diff_rgb(rgb | img::Flip{img::Axis::vertical}, dst), 0);
    }
    {
        cv::Mat dst;
        cv::rotate(cv_rgb, dst, cv::ROTATE_90_CLOCKWISE);
        check("Rotate90CW_RGB",
              max_abs_diff_rgb(rgb | img::Rotate90{img::Direction::clockwise}, dst), 0);
    }
    {
        cv::Mat dst;
        cv_rgb.convertTo(dst, -1, 1.0, static_cast<double>(kBrightnessAmount) * 255.0);
        check("Brightness_RGB", max_abs_diff_rgb(rgb | img::Brightness{kBrightnessAmount}, dst), 1);
    }
    {
        cv::Mat dst;
        cv::cvtColor(cv_rgb, dst, cv::COLOR_RGB2GRAY);
        check("Grayscale_RGB", max_abs_diff_gray(rgb | img::Grayscale{}, dst), 1);
    }
    {
        cv::Mat dst;
        const cv::Mat tint(cv_rgb.rows, cv_rgb.cols, CV_8UC3,
                           cv::Scalar(kOverlayColor.r(), kOverlayColor.g(), kOverlayColor.b()));
        const auto alpha = static_cast<double>(kOverlayAlpha);
        cv::addWeighted(cv_rgb, 1.0 - alpha, tint, alpha, 0.0, dst);
        check("Overlay_RGB",
              max_abs_diff_rgb(
                  rgb | img::ColorOverlayFilter{kOverlayColor, img::Opacity{kOverlayAlpha}}, dst),
              1);
    }
    {
        cv::Mat dst;
        cv::flip(cv_g16, dst, 1);
        check("FlipH_Gray16", max_abs_diff_gray16(g16 | img::Flip{img::Axis::horizontal}, dst), 0);
    }
    {
        cv::Mat dst;
        cv::rotate(cv_g16, dst, cv::ROTATE_90_CLOCKWISE);
        check("Rotate90CW_Gray16",
              max_abs_diff_gray16(g16 | img::Rotate90{img::Direction::clockwise}, dst), 0);
    }
    {
        cv::Mat dst;
        cv_g16.convertTo(dst, -1, 1.0, static_cast<double>(kBrightnessAmount) * 65535.0);
        check("Brightness_Gray16",
              max_abs_diff_gray16(g16 | img::Brightness{kBrightnessAmount}, dst), 1);
    }

    cv::setNumThreads(saved_threads);
    return ok;
#endif
}

} // namespace img_bench
