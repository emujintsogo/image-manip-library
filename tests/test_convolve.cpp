#include "img/border.h"
#include "img/filters/convolve.h"
#include "img/image.h"
#include "img/kernel.h"
#include "img/pixel.h"
#include "img/view.h"

#include <array>
#include <cassert>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

#include <gtest/gtest.h>

namespace external_sensor {

// Custom user-defined pixel struct outside namespace img to prove
// genericity with zero changes to library headers.
struct Thermal16 {
    using channel_type = std::uint16_t;
    static constexpr std::size_t channels = 1;

    constexpr Thermal16() = default;
    constexpr explicit Thermal16(std::uint16_t kelvin_deci) noexcept : data_{kelvin_deci} {}

    [[nodiscard]] constexpr std::uint16_t& operator[](std::size_t i) noexcept {
        assert(i < channels);
        // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-constant-array-index)
        return data_[i];
    }

    [[nodiscard]] constexpr const std::uint16_t& operator[](std::size_t i) const noexcept {
        assert(i < channels);
        // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-constant-array-index)
        return data_[i];
    }

    constexpr bool operator==(const Thermal16&) const = default;

private:
    std::array<channel_type, channels> data_{0};
};

static_assert(img::Pixel<Thermal16>);

} // namespace external_sensor

namespace {

struct BadBorderReturnType {
    int operator()(std::ptrdiff_t coord, std::ptrdiff_t) const { return static_cast<int>(coord); }
    bool operator==(const BadBorderReturnType&) const = default;
};

struct NonRegularBorder {
    NonRegularBorder() = delete;
    std::ptrdiff_t operator()(std::ptrdiff_t coord, std::ptrdiff_t) const { return coord; }
};

static_assert(img::BorderPolicy<img::ClampBorder>);
static_assert(img::BorderPolicy<img::ReflectBorder>);
static_assert(img::BorderPolicy<img::WrapBorder>);
static_assert(!img::BorderPolicy<int>);
static_assert(!img::BorderPolicy<BadBorderReturnType>);
static_assert(!img::BorderPolicy<NonRegularBorder>);

// Concept positive and negative checks for Kernel2D.
struct MissingRadiusKernel {
    [[nodiscard]] std::ptrdiff_t width() const { return 1; }
    [[nodiscard]] std::ptrdiff_t height() const { return 1; }
    [[nodiscard]] float operator()(std::ptrdiff_t, std::ptrdiff_t) const { return 1.0F; }
};

struct BadWeightKernel {
    [[nodiscard]] std::ptrdiff_t width() const { return 1; }
    [[nodiscard]] std::ptrdiff_t height() const { return 1; }
    [[nodiscard]] std::ptrdiff_t radius_x() const { return 0; }
    [[nodiscard]] std::ptrdiff_t radius_y() const { return 0; }
    [[nodiscard]] const char* operator()(std::ptrdiff_t, std::ptrdiff_t) const { return "bad"; }
};

static_assert(img::Kernel2D<img::FixedKernel<1, 1>>);
static_assert(img::Kernel2D<img::FixedKernel<3, 3>>);
static_assert(img::Kernel2D<img::FixedKernel<5, 1>>);
static_assert(img::Kernel2D<img::DynamicKernel>);
static_assert(!img::Kernel2D<int>);
static_assert(!img::Kernel2D<MissingRadiusKernel>);
static_assert(!img::Kernel2D<BadWeightKernel>);

constexpr bool check_constexpr_borders() {
    constexpr img::ClampBorder clamp{};
    constexpr img::ReflectBorder reflect{};
    constexpr img::WrapBorder wrap{};

    return clamp(-5, 4) == 0 && clamp(2, 4) == 2 && clamp(9, 4) == 3 && clamp(-1, 1) == 0 &&
           reflect(-1, 4) == 1 && reflect(-2, 4) == 2 && reflect(4, 4) == 2 && reflect(5, 4) == 1 &&
           reflect(-3, 3) == 1 && reflect(5, 3) == 1 && reflect(-7, 1) == 0 && wrap(-1, 4) == 3 &&
           wrap(-5, 4) == 3 && wrap(4, 4) == 0 && wrap(5, 4) == 1 && wrap(-3, 1) == 0;
}

static_assert(check_constexpr_borders());

template <img::Pixel P> P make_pixel(std::uint8_t base) {
    P px{};
    for (std::size_t c = 0; c < P::channels; ++c) {
        px[c] = static_cast<typename P::channel_type>(base + c * 7U);
    }
    return px;
}

template <typename P> class ConvolveTypedTest : public ::testing::Test {};

using PixelTypes = ::testing::Types<img::Gray, img::RGB, img::RGBA, img::Gray16, img::Rgb32f>;
TYPED_TEST_SUITE(ConvolveTypedTest, PixelTypes);

TYPED_TEST(ConvolveTypedTest, IdentityKernelLeavesImageUnchanged) {
    using P = TypeParam;
    img::Image<P> src(4, 3);
    for (std::size_t y = 0; y < src.height(); ++y) {
        for (std::size_t x = 0; x < src.width(); ++x) {
            src(x, y) = make_pixel<P>(static_cast<std::uint8_t>((y * 4U + x) * 10U + 5U));
        }
    }

    const img::Convolve filter{img::identity()};
    EXPECT_EQ(filter(src), src);
}

TYPED_TEST(ConvolveTypedTest, BoxBlurPreservesConstantImage) {
    using P = TypeParam;
    const P fill = make_pixel<P>(42);
    const img::Image<P> src(5, 4, fill);

    const img::Convolve blur_clamp{img::box(3), img::ClampBorder{}};
    const img::Convolve blur_reflect{img::box(3), img::ReflectBorder{}};
    const img::Convolve blur_wrap{img::box(5), img::WrapBorder{}};

    if constexpr (std::floating_point<typename P::channel_type>) {
        for (const auto& out : {blur_clamp(src), blur_reflect(src), blur_wrap(src)}) {
            ASSERT_EQ(out.width(), src.width());
            ASSERT_EQ(out.height(), src.height());
            for (std::size_t y = 0; y < out.height(); ++y) {
                for (std::size_t x = 0; x < out.width(); ++x) {
                    for (std::size_t c = 0; c < P::channels; ++c) {
                        EXPECT_FLOAT_EQ(out(x, y)[c], src(x, y)[c]);
                    }
                }
            }
        }
    } else {
        EXPECT_EQ(blur_clamp(src), src);
        EXPECT_EQ(blur_reflect(src), src);
        EXPECT_EQ(blur_wrap(src), src);
    }
}

TYPED_TEST(ConvolveTypedTest, EmptyImageStaysEmpty) {
    using P = TypeParam;
    const img::Image<P> empty;
    const img::Convolve blur{img::box(3)};

    EXPECT_TRUE(blur(empty).empty());
}

TEST(KernelValidationTest, RejectsZeroNegativeEvenAndMismatchedWeights) {
    EXPECT_THROW(static_cast<void>(img::DynamicKernel(0, 3)), std::invalid_argument);
    EXPECT_THROW(static_cast<void>(img::DynamicKernel(3, 0)), std::invalid_argument);
    EXPECT_THROW(static_cast<void>(img::DynamicKernel(-3, 3)), std::invalid_argument);
    EXPECT_THROW(static_cast<void>(img::DynamicKernel(2, 3)), std::invalid_argument);
    EXPECT_THROW(static_cast<void>(img::DynamicKernel(3, 4)), std::invalid_argument);
    EXPECT_THROW(static_cast<void>(img::DynamicKernel(3, 3, std::vector<float>{1.0F, 2.0F})),
                 std::invalid_argument);
    EXPECT_THROW(static_cast<void>(img::box(0)), std::invalid_argument);
    EXPECT_THROW(static_cast<void>(img::box(-1)), std::invalid_argument);
    EXPECT_THROW(static_cast<void>(img::box(2)), std::invalid_argument);
    EXPECT_THROW(static_cast<void>(img::box(4)), std::invalid_argument);

    const auto k = img::box(3);
    EXPECT_THROW(static_cast<void>(k.at(-1, 0)), std::out_of_range);
    EXPECT_THROW(static_cast<void>(k.at(3, 0)), std::out_of_range);
    EXPECT_THROW(static_cast<void>(img::identity().at(1, 0)), std::out_of_range);
}

TEST(ConvolveTest, HandComputed3x3CenterAndCornersAcrossBorderPolicies) {
    // 3x3 Gray image:
    //  10  20  30
    //  40  50  60
    //  70  80  90
    img::Image<img::Gray> src(3, 3);
    const std::array<std::uint8_t, 9> vals = {10, 20, 30, 40, 50, 60, 70, 80, 90};
    for (std::size_t y = 0; y < 3; ++y) {
        for (std::size_t x = 0; x < 3; ++x) {
            src(x, y) = img::Gray{vals.at(y * 3 + x)};
        }
    }

    const img::FixedKernel<3, 3> kernel(std::array<float, 9>{
        0.0F,
        0.25F,
        0.0F, //
        0.0F,
        0.50F,
        0.25F, //
        0.0F,
        0.00F,
        0.0F, //
    });

    const auto clamped = img::convolve(src, kernel, img::ClampBorder{});
    EXPECT_EQ(clamped(1, 1), img::Gray{45});
    EXPECT_EQ(clamped(0, 0), img::Gray{13});
    EXPECT_EQ(clamped(2, 0), img::Gray{30});

    const auto reflected = img::convolve(src, kernel, img::ReflectBorder{});
    EXPECT_EQ(reflected(1, 1), img::Gray{45});
    EXPECT_EQ(reflected(0, 0), img::Gray{20});
    EXPECT_EQ(reflected(2, 0), img::Gray{35});

    const auto wrapped = img::convolve(src, kernel, img::WrapBorder{});
    EXPECT_EQ(wrapped(1, 1), img::Gray{45});
    EXPECT_EQ(wrapped(0, 0), img::Gray{28});
    EXPECT_EQ(wrapped(2, 0), img::Gray{40});
}

TEST(ConvolveTest, SmallImagesAndOversizedKernelWorkWithoutOutOfBounds) {
    const img::Image<img::RGB> one_by_one(1, 1, img::RGB{12, 34, 56});
    EXPECT_EQ(img::convolve(one_by_one, img::box(3), img::ClampBorder{}), one_by_one);
    EXPECT_EQ(img::convolve(one_by_one, img::box(3), img::ReflectBorder{}), one_by_one);
    EXPECT_EQ(img::convolve(one_by_one, img::box(3), img::WrapBorder{}), one_by_one);

    const img::Image<img::Gray> small_const(3, 3, img::Gray{77});
    const auto big_kernel = img::box(7);
    EXPECT_EQ(img::convolve(small_const, big_kernel, img::ClampBorder{}), small_const);
    EXPECT_EQ(img::convolve(small_const, big_kernel, img::ReflectBorder{}), small_const);
    EXPECT_EQ(img::convolve(small_const, big_kernel, img::WrapBorder{}), small_const);
}

TEST(ConvolveTest, SaturatesOverflowAndNegativeResults) {
    const img::Image<img::Gray> bright(3, 3, img::Gray{200});
    const img::FixedKernel<1, 1> amplify(std::array<float, 1>{2.0F});
    const img::FixedKernel<1, 1> negate(std::array<float, 1>{-1.0F});

    EXPECT_EQ(img::convolve(bright, amplify)(1, 1), img::Gray{255});
    EXPECT_EQ(img::convolve(bright, negate)(1, 1), img::Gray{0});
}

TEST(ConvolveTest, WorksWithStridedViewAndFloatOutputType) {
    img::Image<img::RGB> src(4, 4, img::RGB{10, 20, 30});
    src(2, 2) = img::RGB{100, 110, 120};

    const auto sub = img::subview(src, 1, 1, 3, 3);
    const img::Image<img::Rgb32f> float_out =
        img::convolve<img::Rgb32f>(img::ImageView<const img::RGB>(sub), img::identity());

    ASSERT_EQ(float_out.width(), 3U);
    ASSERT_EQ(float_out.height(), 3U);
    EXPECT_FLOAT_EQ(float_out(1, 1).r(), 100.0F);
    EXPECT_FLOAT_EQ(float_out(1, 1).g(), 110.0F);
    EXPECT_FLOAT_EQ(float_out(1, 1).b(), 120.0F);
}

TEST(ConvolveTest, CustomExternalPixelStructRunsThroughConvolve) {
    using external_sensor::Thermal16;

    const img::Image<Thermal16> frame(3, 3, Thermal16{3100});
    const img::Convolve blur{img::box(3), img::ReflectBorder{}};
    const img::Image<Thermal16> smoothed = blur(frame);

    EXPECT_EQ(smoothed, frame);
}

} // namespace
