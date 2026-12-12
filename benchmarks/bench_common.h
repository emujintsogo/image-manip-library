#pragma once

#include "img/image.h"
#include "img/pixel.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

#if IMAGE_MANIP_HAS_OPENCV
#include <opencv2/core.hpp>
#endif

namespace img_bench {

inline constexpr img::RGB kOverlayColor{66, 145, 235};
inline constexpr float kOverlayAlpha = 0.25F;
inline constexpr float kBrightnessAmount = 0.1F;

[[nodiscard]] inline img::Image<img::RGB> make_synthetic_rgb(std::size_t width,
                                                             std::size_t height) {
    img::Image<img::RGB> image(width, height);
    auto pixels = image.pixels();
    for (std::size_t i = 0; i < pixels.size(); ++i) {
        const std::size_t h = (i * 2654435761ULL) ^ (i >> 7U);
        pixels[i] = img::RGB{
            static_cast<std::uint8_t>(h & 0xFFU),
            static_cast<std::uint8_t>((h >> 8U) & 0xFFU),
            static_cast<std::uint8_t>((h >> 16U) & 0xFFU),
        };
    }
    return image;
}

[[nodiscard]] inline img::Image<img::Gray16> make_synthetic_gray16(std::size_t width,
                                                                   std::size_t height) {
    img::Image<img::Gray16> image(width, height);
    auto pixels = image.pixels();
    for (std::size_t i = 0; i < pixels.size(); ++i) {
        const std::size_t h = (i * 2654435761ULL) ^ (i >> 5U);
        pixels[i] = img::Gray16{static_cast<std::uint16_t>(h & 0xFFFFU)};
    }
    return image;
}

#if IMAGE_MANIP_HAS_OPENCV

[[nodiscard]] inline int default_opencv_threads() {
    static const int kDefaultThreads = cv::getNumThreads();
    return kDefaultThreads;
}

[[nodiscard]] inline cv::Mat to_cv_mat(const img::Image<img::RGB>& image) {
    cv::Mat mat(static_cast<int>(image.height()), static_cast<int>(image.width()), CV_8UC3);
    std::memcpy(mat.data, image.data(), image.size() * sizeof(img::RGB));
    return mat;
}

[[nodiscard]] inline cv::Mat to_cv_mat(const img::Image<img::Gray16>& image) {
    cv::Mat mat(static_cast<int>(image.height()), static_cast<int>(image.width()), CV_16UC1);
    std::memcpy(mat.data, image.data(), image.size() * sizeof(img::Gray16));
    return mat;
}

[[nodiscard]] inline int max_abs_diff_rgb(const img::Image<img::RGB>& a, const cv::Mat& b) {
    if (b.type() != CV_8UC3 || static_cast<std::size_t>(b.cols) != a.width() ||
        static_cast<std::size_t>(b.rows) != a.height()) {
        return -1;
    }
    int max_diff = 0;
    for (std::size_t y = 0; y < a.height(); ++y) {
        const auto* row = b.ptr<cv::Vec3b>(static_cast<int>(y));
        for (std::size_t x = 0; x < a.width(); ++x) {
            const img::RGB& px = a(x, y);
            // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
            const cv::Vec3b& cv_px = row[x];
            max_diff = std::max(max_diff, std::abs(static_cast<int>(px.r()) - cv_px[0]));
            max_diff = std::max(max_diff, std::abs(static_cast<int>(px.g()) - cv_px[1]));
            max_diff = std::max(max_diff, std::abs(static_cast<int>(px.b()) - cv_px[2]));
        }
    }
    return max_diff;
}

[[nodiscard]] inline int max_abs_diff_gray(const img::Image<img::Gray>& a, const cv::Mat& b) {
    if (b.type() != CV_8UC1 || static_cast<std::size_t>(b.cols) != a.width() ||
        static_cast<std::size_t>(b.rows) != a.height()) {
        return -1;
    }
    int max_diff = 0;
    for (std::size_t y = 0; y < a.height(); ++y) {
        const auto* row = b.ptr<std::uint8_t>(static_cast<int>(y));
        for (std::size_t x = 0; x < a.width(); ++x) {
            // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
            const int diff = std::abs(static_cast<int>(a(x, y).v()) - static_cast<int>(row[x]));
            max_diff = std::max(max_diff, diff);
        }
    }
    return max_diff;
}

[[nodiscard]] inline int max_abs_diff_gray16(const img::Image<img::Gray16>& a, const cv::Mat& b) {
    if (b.type() != CV_16UC1 || static_cast<std::size_t>(b.cols) != a.width() ||
        static_cast<std::size_t>(b.rows) != a.height()) {
        return -1;
    }
    int max_diff = 0;
    for (std::size_t y = 0; y < a.height(); ++y) {
        const auto* row = b.ptr<std::uint16_t>(static_cast<int>(y));
        for (std::size_t x = 0; x < a.width(); ++x) {
            // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
            const int diff = std::abs(static_cast<int>(a(x, y).v()) - static_cast<int>(row[x]));
            max_diff = std::max(max_diff, diff);
        }
    }
    return max_diff;
}

#endif // IMAGE_MANIP_HAS_OPENCV

void register_ops_vs_opencv_benchmarks();
void register_design_benchmarks();
void register_external_benchmarks();
[[nodiscard]] bool verify_ops_vs_opencv();
[[nodiscard]] bool verify_design_benchmarks();
[[nodiscard]] bool verify_external_benchmarks();

} // namespace img_bench
