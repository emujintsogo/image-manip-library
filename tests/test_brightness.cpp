#include "img/filters/brightness.h"
#include "img/filters/transform.h"
#include "img/image.h"
#include "img/pipeline.h"
#include "img/pixel.h"
#include "img/types.h"

#include <concepts>
#include <cstddef>
#include <limits>

#include <gtest/gtest.h>

namespace {

static_assert(img::PointOp<img::Brightness, img::Gray>);
static_assert(img::PointOp<img::Brightness, img::Gray16>);
static_assert(img::PointOp<img::Brightness, img::RGB>);
static_assert(img::PointOp<img::Brightness, img::RGBA>);
static_assert(img::PointOp<img::Brightness, img::Rgb32f>);
static_assert(!img::ImageFilter<img::Brightness, img::RGB>);

// The exact-value tests use 0.2: 0.2 of 255 is 51, a whole number. With 0.1
// the result would sit on a .5 tie (0.1 of 255 is 25.5), and since 0.1F is
// stored as 0.100000001..., which way it rounds is down to float error.

// works at compile time too
static_assert(img::Brightness{0.2F}(img::RGB{100, 80, 200}) == img::RGB{151, 131, 251});

// a plain `Brightness b;` changes nothing: amount defaults to 0 (without the
// default, this wouldn't compile, since it would read an uninitialized amount)
constexpr img::RGB apply_default_brightness(img::RGB pixel) {
    const img::Brightness brightness;
    return brightness(pixel);
}
static_assert(apply_default_brightness(img::RGB{100, 80, 200}) == img::RGB{100, 80, 200});

// every channel set to a mid value: 100 for integer channels, 0.25 for float
template <img::Pixel P> P sample_pixel() {
    using T = typename P::channel_type;
    P pixel{};
    for (std::size_t c = 0; c < P::channels; ++c) {
        if constexpr (std::floating_point<T>) {
            pixel[c] = T{0.25F};
        } else {
            pixel[c] = T{100};
        }
    }
    return pixel;
}

// top of the channel range: 255, 65535 or 1.0
template <typename T> constexpr T channel_max() {
    if constexpr (std::floating_point<T>) {
        return T{1};
    } else {
        return std::numeric_limits<T>::max();
    }
}

template <typename P> class BrightnessTypedTest : public ::testing::Test {};

using PixelTypes = ::testing::Types<img::Gray, img::RGB, img::RGBA, img::Gray16, img::Rgb32f>;
TYPED_TEST_SUITE(BrightnessTypedTest, PixelTypes);

TYPED_TEST(BrightnessTypedTest, ZeroAmountLeavesPixelUnchanged) {
    using P = TypeParam;
    const P pixel = sample_pixel<P>();

    EXPECT_EQ(img::Brightness{0.0F}(pixel), pixel);
}

TYPED_TEST(BrightnessTypedTest, FullAmountClampsColorChannelsAtTop) {
    using P = TypeParam;
    const P pixel = sample_pixel<P>();

    const P result = img::Brightness{1.0F}(pixel);

    for (std::size_t c = 0; c < img::color_channels_v<P>; ++c) {
        EXPECT_EQ(result[c], channel_max<typename P::channel_type>());
    }
    // alpha (RGBA only) stays the same
    for (std::size_t c = img::color_channels_v<P>; c < P::channels; ++c) {
        EXPECT_EQ(result[c], pixel[c]);
    }
}

TYPED_TEST(BrightnessTypedTest, NegativeFullAmountClampsColorChannelsAtZero) {
    using P = TypeParam;
    const P pixel = sample_pixel<P>();

    const P result = img::Brightness{-1.0F}(pixel);

    for (std::size_t c = 0; c < img::color_channels_v<P>; ++c) {
        EXPECT_EQ(result[c], typename P::channel_type{0});
    }
    for (std::size_t c = img::color_channels_v<P>; c < P::channels; ++c) {
        EXPECT_EQ(result[c], pixel[c]);
    }
}

TEST(BrightnessTest, BrightensRgb) {
    // 0.2 of 255 is 51
    EXPECT_EQ(img::Brightness{0.2F}(img::RGB{100, 80, 200}), (img::RGB{151, 131, 251}));
}

TEST(BrightnessTest, DarkensRgbWithNegativeAmount) {
    EXPECT_EQ(img::Brightness{-0.2F}(img::RGB{100, 80, 200}), (img::RGB{49, 29, 149}));
}

TEST(BrightnessTest, ClampsInsteadOfWrappingAround) {
    // 250 + 51 would pass 255, and 5 - 51 would go below 0
    EXPECT_EQ(img::Brightness{0.2F}(img::RGB{250, 5, 128}), (img::RGB{255, 56, 179}));
    EXPECT_EQ(img::Brightness{-0.2F}(img::RGB{250, 5, 128}), (img::RGB{199, 0, 77}));
}

TEST(BrightnessTest, KeepsAlpha) {
    EXPECT_EQ(img::Brightness{0.2F}(img::RGBA{100, 80, 200, 77}), (img::RGBA{151, 131, 251, 77}));
}

TEST(BrightnessTest, ScalesWithGray16Range) {
    // 0.2 of 65535 is 13107
    EXPECT_EQ(img::Brightness{0.2F}(img::Gray16{1000}), img::Gray16{14107});
}

TEST(BrightnessTest, ClampsFloatChannelsToZeroAndOne) {
    const img::Rgb32f pixel{0.5F, 0.95F, 0.05F};

    const img::Rgb32f brighter = img::Brightness{0.2F}(pixel);
    EXPECT_FLOAT_EQ(brighter.r(), 0.7F);
    EXPECT_FLOAT_EQ(brighter.g(), 1.0F);
    EXPECT_FLOAT_EQ(brighter.b(), 0.25F);

    const img::Rgb32f darker = img::Brightness{-0.2F}(pixel);
    EXPECT_FLOAT_EQ(darker.r(), 0.3F);
    EXPECT_FLOAT_EQ(darker.g(), 0.75F);
    EXPECT_FLOAT_EQ(darker.b(), 0.0F);
}

TEST(BrightnessPipelineTest, AppliesToEveryPixel) {
    const img::Image<img::RGB> image(2, 1, img::RGB{100, 80, 200});

    EXPECT_EQ(image | img::Brightness{0.2F}, (img::Image<img::RGB>(2, 1, img::RGB{151, 131, 251})));
}

TEST(BrightnessPipelineTest, ChainsWithFlip) {
    img::Image<img::RGB> image(2, 1);
    image(0, 0) = img::RGB{100, 80, 200};
    image(1, 0) = img::RGB{0, 0, 0};

    // the flip swaps the two pixels, then each brightens by 51
    img::Image<img::RGB> expected(2, 1);
    expected(0, 0) = img::RGB{51, 51, 51};
    expected(1, 0) = img::RGB{151, 131, 251};

    EXPECT_EQ(image | img::Flip{img::Axis::horizontal} | img::Brightness{0.2F}, expected);
}

TEST(BrightnessPipelineTest, FusesWithoutUsingDeclaration) {
    // Brightness is in namespace img, so `op | op` is found without
    // `using img::operator|;`
    const img::Image<img::RGB> image(2, 1, img::RGB{100, 80, 200});

    EXPECT_EQ(image | (img::Brightness{0.2F} | img::Brightness{0.2F}),
              image | img::Brightness{0.2F} | img::Brightness{0.2F});
}

} // namespace
