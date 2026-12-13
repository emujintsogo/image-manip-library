#pragma once

// Proof of concept: a 3D volume with voxel spacing, whose axial, coronal and
// sagittal slices are strided img::ImageView objects into one buffer (no copies),
// and a display window picked from its histogram. See poc_volume.cpp.

#include "img/image.h"
#include "img/numeric.h"
#include "img/pixel.h"
#include "img/view.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <type_traits>
#include <vector>

namespace poc {

// ---------- a signed 16-bit voxel, defined outside the library ----------

struct Gray16s {
    using channel_type = std::int16_t;
    static constexpr std::size_t channels = 1;

    constexpr Gray16s() = default;
    constexpr explicit Gray16s(std::int16_t v) noexcept : data_{v} {}

    [[nodiscard]] constexpr std::int16_t v() const noexcept { return data_[0]; }
    [[nodiscard]] constexpr std::int16_t& operator[](std::size_t i) noexcept {
        assert(i < channels);
        return data_[i]; // NOLINT(cppcoreguidelines-pro-bounds-constant-array-index)
    }
    [[nodiscard]] constexpr const std::int16_t& operator[](std::size_t i) const noexcept {
        assert(i < channels);
        return data_[i]; // NOLINT(cppcoreguidelines-pro-bounds-constant-array-index)
    }
    constexpr bool operator==(const Gray16s&) const = default;

private:
    std::array<std::int16_t, 1> data_{0};
};

static_assert(img::Pixel<Gray16s>, "a signed voxel fits the Pixel concept as it is");

// ---------- Volume<P>: one buffer, voxel spacing, slice views ----------

struct Spacing {
    float x_mm;
    float y_mm;
    float z_mm;
};

// voxel (x, y, z) at index (z * height + y) * width + x, as NIfTI stores it
template <img::Pixel P> class Volume {
public:
    Volume(std::size_t width, std::size_t height, std::size_t depth, Spacing spacing)
        : width_(width), height_(height), depth_(depth), spacing_(spacing),
          voxels_(width * height * depth) {}

    [[nodiscard]] std::size_t width() const noexcept { return width_; }
    [[nodiscard]] std::size_t height() const noexcept { return height_; }
    [[nodiscard]] std::size_t depth() const noexcept { return depth_; }
    [[nodiscard]] Spacing spacing() const noexcept { return spacing_; }
    [[nodiscard]] std::span<P> voxels() noexcept { return voxels_; }
    [[nodiscard]] std::span<const P> voxels() const noexcept { return voxels_; }

    // x across, y down: one contiguous plane
    [[nodiscard]] img::ImageView<const P> axial(std::size_t z) const {
        return {plane_origin(0, 0, z), w(), h(), 1, w()};
    }
    // x across, z down: rows are a whole plane apart
    [[nodiscard]] img::ImageView<const P> coronal(std::size_t y) const {
        return {plane_origin(0, y, 0), w(), d(), 1, w() * h()};
    }
    // y across, z down: neighbors are a whole row apart
    [[nodiscard]] img::ImageView<const P> sagittal(std::size_t x) const {
        return {plane_origin(x, 0, 0), h(), d(), w(), w() * h()};
    }

private:
    [[nodiscard]] const P* plane_origin(std::size_t x, std::size_t y, std::size_t z) const {
        return voxels_.data() + ((z * height_ + y) * width_ + x);
    }
    [[nodiscard]] std::ptrdiff_t w() const noexcept { return static_cast<std::ptrdiff_t>(width_); }
    [[nodiscard]] std::ptrdiff_t h() const noexcept { return static_cast<std::ptrdiff_t>(height_); }
    [[nodiscard]] std::ptrdiff_t d() const noexcept { return static_cast<std::ptrdiff_t>(depth_); }

    std::size_t width_;
    std::size_t height_;
    std::size_t depth_;
    Spacing spacing_;
    std::vector<P> voxels_;
};

// ---------- histogram and the automatic display window ----------

// numpy's default percentile (linear between the two nearest ranks), on a
// histogram of non-negative values
inline double percentile(const std::vector<std::uint64_t>& hist, std::size_t first_bin, double q) {
    std::uint64_t n = 0;
    for (std::size_t v = first_bin; v < hist.size(); ++v) {
        n += hist[v];
    }
    if (n == 0) {
        throw std::invalid_argument("no voxels to take a percentile of");
    }
    const double pos = q / 100.0 * static_cast<double>(n - 1);
    const auto k = static_cast<std::uint64_t>(std::floor(pos));
    auto value_at_rank = [&](std::uint64_t rank) {
        std::uint64_t seen = 0;
        for (std::size_t v = first_bin; v < hist.size(); ++v) {
            seen += hist[v];
            if (seen > rank) {
                return static_cast<double>(v);
            }
        }
        return static_cast<double>(hist.size() - 1);
    };
    const double lo = value_at_rank(k);
    const double hi = value_at_rank(std::min(k + 1, n - 1));
    return lo + (pos - static_cast<double>(k)) * (hi - lo);
}

struct Window {
    int shift;
    int lo;
    int hi;
    int head_min;
    std::uint64_t negatives;
};

// the rule nifti_to_raw.py uses, with Python's round-half-to-even
inline Window auto_window(const Volume<Gray16s>& volume) {
    std::vector<std::uint64_t> hist(32768, 0);
    std::uint64_t negatives = 0;
    for (const Gray16s& voxel : volume.voxels()) {
        if (voxel.v() < 0) {
            ++negatives;
            ++hist[0]; // clipped to 0, as the converter does
        } else {
            ++hist[static_cast<std::size_t>(voxel.v())];
        }
    }
    auto round_even = [](double x) { return static_cast<int>(std::nearbyint(x)); };
    const double robust_max = percentile(hist, 1, 99.5);
    const int head_min = round_even(0.10 * robust_max);
    const int hi_raw = round_even(percentile(hist, static_cast<std::size_t>(head_min), 99.5));
    const int shift = std::max(1, round_even(0.01 * hi_raw));
    return {shift, shift, shift + hi_raw, head_min, negatives};
}

// ---------- display: one 65,536-entry table, applied to a view ----------

struct Lookup {
    const img::Gray* table;
    [[nodiscard]] img::Gray operator()(const Gray16s& p) const noexcept {
        return table[static_cast<std::uint16_t>(p.v())];
    }
};

inline std::vector<img::Gray> display_table(const Window& w, double gamma) {
    std::vector<img::Gray> table(65536);
    for (int raw = -32768; raw <= 32767; ++raw) {
        const double clipped = std::max(raw, 0);
        const double shifted = std::min(clipped + w.shift, 65535.0);
        const double t = std::clamp((shifted - w.lo) / (w.hi - w.lo), 0.0, 1.0);
        table[static_cast<std::uint16_t>(raw)] =
            img::Gray{img::saturate_cast<std::uint8_t>(255.0 * std::pow(t, gamma))};
    }
    return table;
}

// `image | op` for a view: the one piece the pipeline doesn't offer yet
template <typename T, typename Op> auto apply_to_view(img::ImageView<T> view, const Op& op) {
    using Out = std::invoke_result_t<const Op&, const std::remove_const_t<T>&>;
    img::Image<Out> out(static_cast<std::size_t>(view.width()),
                        static_cast<std::size_t>(view.height()));
    for (std::ptrdiff_t y = 0; y < view.height(); ++y) {
        for (std::ptrdiff_t x = 0; x < view.width(); ++x) {
            out(static_cast<std::size_t>(x), static_cast<std::size_t>(y)) = op(view(x, y));
        }
    }
    return out;
}

} // namespace poc
