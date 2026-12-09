#include "img/border.h"
#include "img/filters/convolve.h"
#include "img/filters/gaussian.h"
#include "img/image.h"
#include "img/pipeline.h"
#include "img/pixel.h"
#include "img/types.h"
#include "img/view.h"

#include <cmath>
#include <concepts>
#include <cstddef>
#include <cstdint>

#include <gtest/gtest.h>

namespace {

static_assert(img::ImageFilter<img::GaussianBlur<>, img::RGB>);
static_assert(img::ImageFilter<img::GaussianBlur<img::ReflectBorder>, img::RGBA>);
static_assert(!img::PointOp<img::GaussianBlur<>, img::RGB>);
static_assert(img::Pixel<img::detail::FloatPixel<1>>);
static_assert(img::Pixel<img::detail::FloatPixel<3>>);
static_assert(img::Pixel<img::detail::FloatPixel<4>>);

template <img::Pixel P> P make_pixel(std::uint8_t base) {
    P px{};
    for (std::size_t c = 0; c < P::channels; ++c) {
        px[c] = static_cast<typename P::channel_type>(base + c * 9U);
    }
    return px;
}

template <typename P> class GaussianTypedTest : public ::testing::Test {};

using PixelTypes = ::testing::Types<img::Gray, img::RGB, img::RGBA, img::Gray16, img::Rgb32f>;
TYPED_TEST_SUITE(GaussianTypedTest, PixelTypes);

TEST(GaussianKernelTest, WeightsAreSymmetricAndNormalized) {
    for (const double s : {0.5, 1.0, 2.0, 4.0}) {
        const img::Sigma sigma{s};
        const auto expected_r = static_cast<std::ptrdiff_t>(std::ceil(3.0 * s));
        const std::ptrdiff_t expected_k = 2 * expected_r + 1;

        const auto row = img::gaussian_1d_row(sigma);
        ASSERT_EQ(row.width(), expected_k);
        ASSERT_EQ(row.height(), 1);
        ASSERT_EQ(row.radius_x(), expected_r);
        ASSERT_EQ(row.radius_y(), 0);

        const auto col = img::gaussian_1d_col(sigma);
        ASSERT_EQ(col.width(), 1);
        ASSERT_EQ(col.height(), expected_k);

        float sum_1d = 0.0F;
        for (std::ptrdiff_t i = 0; i < expected_k; ++i) {
            EXPECT_FLOAT_EQ(row(i, 0), row(expected_k - 1 - i, 0));
            EXPECT_FLOAT_EQ(row(i, 0), col(0, i));
            EXPECT_GT(row(i, 0), 0.0F);
            sum_1d += row(i, 0);
        }
        EXPECT_NEAR(sum_1d, 1.0F, 1e-6F);

        const auto k2d = img::gaussian_2d(sigma);
        ASSERT_EQ(k2d.width(), expected_k);
        ASSERT_EQ(k2d.height(), expected_k);

        float sum_2d = 0.0F;
        for (std::ptrdiff_t y = 0; y < expected_k; ++y) {
            for (std::ptrdiff_t x = 0; x < expected_k; ++x) {
                EXPECT_FLOAT_EQ(k2d(x, y), k2d(expected_k - 1 - x, y));
                EXPECT_FLOAT_EQ(k2d(x, y), k2d(x, expected_k - 1 - y));
                EXPECT_FLOAT_EQ(k2d(x, y), k2d(y, x));
                sum_2d += k2d(x, y);
            }
        }
        EXPECT_NEAR(sum_2d, 1.0F, 1e-6F);
    }
}

TYPED_TEST(GaussianTypedTest, PreservesConstantImage) {
    using P = TypeParam;
    const P fill = make_pixel<P>(73);
    const img::Image<P> src(9, 7, fill);

    const auto out = src | img::GaussianBlur{img::Sigma{1.5}};
    ASSERT_EQ(out.width(), src.width());
    ASSERT_EQ(out.height(), src.height());

    if constexpr (std::floating_point<typename P::channel_type>) {
        for (std::size_t y = 0; y < out.height(); ++y) {
            for (std::size_t x = 0; x < out.width(); ++x) {
                for (std::size_t c = 0; c < P::channels; ++c) {
                    EXPECT_NEAR(out(x, y)[c], src(x, y)[c], 1e-4F);
                }
            }
        }
    } else {
        EXPECT_EQ(out, src);
    }
}

TYPED_TEST(GaussianTypedTest, EmptyImageStaysEmpty) {
    using P = TypeParam;
    const img::Image<P> empty;
    const img::GaussianBlur blur{img::Sigma{2.0}};

    EXPECT_TRUE((empty | blur).empty());
}

TEST(GaussianBlurTest, ImpulseReproducesSymmetric2DGaussian) {
    const img::Sigma sigma{1.5};
    const auto k2d = img::gaussian_2d(sigma);
    const auto k = static_cast<std::size_t>(k2d.width());
    const std::size_t center = k / 2;

    img::Image<img::Rgb32f> impulse(k, k, img::Rgb32f{0.0F, 0.0F, 0.0F});
    impulse(center, center) = img::Rgb32f{1.0F, 1.0F, 1.0F};

    const auto blurred = impulse | img::GaussianBlur{sigma};
    for (std::size_t y = 0; y < k; ++y) {
        for (std::size_t x = 0; x < k; ++x) {
            const float expected =
                k2d(static_cast<std::ptrdiff_t>(x), static_cast<std::ptrdiff_t>(y));
            EXPECT_NEAR(blurred(x, y).r(), expected, 1e-6F);
            EXPECT_NEAR(blurred(x, y).g(), expected, 1e-6F);
            EXPECT_NEAR(blurred(x, y).b(), expected, 1e-6F);
            EXPECT_NEAR(blurred(x, y).r(), blurred(k - 1 - x, y).r(), 1e-6F);
            EXPECT_NEAR(blurred(x, y).r(), blurred(x, k - 1 - y).r(), 1e-6F);
        }
    }
}

TEST(GaussianBlurTest, SeparableMatchesDirect2DOn8BitRgb) {
    const img::Sigma sigma{2.0};
    img::Image<img::RGB> src(21, 17);
    for (std::size_t y = 0; y < src.height(); ++y) {
        for (std::size_t x = 0; x < src.width(); ++x) {
            src(x, y) = img::RGB{
                static_cast<std::uint8_t>((x * 19U + y * 31U) % 256U),
                static_cast<std::uint8_t>((x * 43U + y * 11U + 50U) % 256U),
                static_cast<std::uint8_t>((x * 7U + y * 59U + 120U) % 256U),
            };
        }
    }

    const auto sep = src | img::GaussianBlur{sigma, img::ClampBorder{}};
    const auto direct = img::convolve(src, img::gaussian_2d(sigma), img::ClampBorder{});

    ASSERT_EQ(sep.width(), direct.width());
    ASSERT_EQ(sep.height(), direct.height());
    for (std::size_t y = 0; y < src.height(); ++y) {
        for (std::size_t x = 0; x < src.width(); ++x) {
            for (std::size_t c = 0; c < img::RGB::channels; ++c) {
                const int diff =
                    std::abs(static_cast<int>(sep(x, y)[c]) - static_cast<int>(direct(x, y)[c]));
                EXPECT_LE(diff, 1);
            }
        }
    }
}

TEST(GaussianBlurTest, SeparableMatchesDirect2DOnRgb32fAndReflectBorder) {
    const img::Sigma sigma{2.0};
    img::Image<img::Rgb32f> src(19, 15);
    for (std::size_t y = 0; y < src.height(); ++y) {
        for (std::size_t x = 0; x < src.width(); ++x) {
            src(x, y) = img::Rgb32f{
                static_cast<float>((x * 13U + y * 7U) % 100U) / 100.0F,
                static_cast<float>((x * 29U + y * 17U) % 100U) / 100.0F,
                static_cast<float>((x * 5U + y * 37U) % 100U) / 100.0F,
            };
        }
    }

    const auto sep = src | img::GaussianBlur{sigma, img::ReflectBorder{}};
    const auto direct = img::convolve(src, img::gaussian_2d(sigma), img::ReflectBorder{});

    ASSERT_EQ(sep.width(), direct.width());
    ASSERT_EQ(sep.height(), direct.height());
    for (std::size_t y = 0; y < src.height(); ++y) {
        for (std::size_t x = 0; x < src.width(); ++x) {
            for (std::size_t c = 0; c < img::Rgb32f::channels; ++c) {
                EXPECT_NEAR(sep(x, y)[c], direct(x, y)[c], 1e-5F);
            }
        }
    }
}

TEST(GaussianBlurTest, WorksOnStridedSubview) {
    img::Image<img::RGB> src(12, 12, img::RGB{10, 20, 30});
    src(6, 6) = img::RGB{250, 250, 250};

    const auto sub = img::subview(src, 2, 2, 8, 8);
    const img::GaussianBlur blur{img::Sigma{1.0}};
    const auto out = blur(img::ImageView<const img::RGB>(sub));

    ASSERT_EQ(out.width(), 8U);
    ASSERT_EQ(out.height(), 8U);
    EXPECT_GT(out(4, 4).r(), 10U);
    EXPECT_LT(out(4, 4).r(), 250U);
}

} // namespace
