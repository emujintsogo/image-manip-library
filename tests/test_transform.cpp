#include "img/filters/transform.h"
#include "img/image.h"
#include "img/pixel.h"

#include <algorithm>
#include <cstddef>
#include <initializer_list>
#include <stdexcept>

#include <gtest/gtest.h>

namespace {

template <img::Pixel P> P make_pixel(std::size_t id) {
    P pixel{};
    for (std::size_t c = 0; c < P::channels; ++c) {
        pixel[c] = static_cast<typename P::channel_type>(id);
    }
    return pixel;
}

// build a width x height image from pixel ids
template <img::Pixel P>
img::Image<P> image_from_ids(std::size_t width, std::size_t height,
                             std::initializer_list<std::size_t> ids) {
    img::Image<P> image(width, height);
    if (ids.size() != image.size()) {
        throw std::invalid_argument("Expected one id per pixel");
    }
    std::ranges::transform(ids, image.pixels().begin(),
                           [](std::size_t id) { return make_pixel<P>(id); });
    return image;
}

template <typename P> class FlipTypedTest : public ::testing::Test {};

using PixelTypes = ::testing::Types<img::Gray, img::RGB, img::RGBA, img::Gray16, img::Rgb32f>;
TYPED_TEST_SUITE(FlipTypedTest, PixelTypes);

// horizontal flip tests

TYPED_TEST(FlipTypedTest, HorizontalMirrorsEachRowOf3x2Image) {
    using P = TypeParam;
    const img::Flip flip{img::Axis::horizontal};

    const auto src = image_from_ids<P>(3, 2, {0, 1, 2, 3, 4, 5});
    const auto expected = image_from_ids<P>(3, 2, {2, 1, 0, 5, 4, 3});

    EXPECT_EQ(flip(src), expected);
}

TYPED_TEST(FlipTypedTest, HorizontalLeavesSingleColumn1x5ImageUnchanged) {
    using P = TypeParam;
    const img::Flip flip{img::Axis::horizontal};

    // Edge case: 1-pixel-wide image (its own mirror image)
    const auto src = image_from_ids<P>(1, 5, {0, 1, 2, 3, 4});

    EXPECT_EQ(flip(src), src);
}

TYPED_TEST(FlipTypedTest, HorizontalTwiceRestoresOriginal) {
    using P = TypeParam;
    const img::Flip flip{img::Axis::horizontal};

    const auto wide = image_from_ids<P>(3, 2, {0, 1, 2, 3, 4, 5});
    const auto tall = image_from_ids<P>(1, 5, {0, 1, 2, 3, 4});

    EXPECT_EQ(flip(flip(wide)), wide);
    EXPECT_EQ(flip(flip(tall)), tall);
}

TYPED_TEST(FlipTypedTest, HorizontalKeepsEmptyImageEmpty) {
    using P = TypeParam;
    const img::Flip flip{img::Axis::horizontal};

    EXPECT_TRUE(flip(img::Image<P>{}).empty());
}

// vertical flip tests

TYPED_TEST(FlipTypedTest, VerticalSwapsRowsOf3x2Image) {
    using P = TypeParam;
    const img::Flip flip{img::Axis::vertical};

    const auto src = image_from_ids<P>(3, 2, {0, 1, 2, 3, 4, 5});
    const auto expected = image_from_ids<P>(3, 2, {3, 4, 5, 0, 1, 2});

    EXPECT_EQ(flip(src), expected);
}

TYPED_TEST(FlipTypedTest, VerticalTwiceRestoresOriginal) {
    using P = TypeParam;
    const img::Flip flip{img::Axis::vertical};

    const auto wide = image_from_ids<P>(3, 2, {0, 1, 2, 3, 4, 5});
    const auto tall = image_from_ids<P>(1, 5, {0, 1, 2, 3, 4});

    EXPECT_EQ(flip(flip(wide)), wide);
    EXPECT_EQ(flip(flip(tall)), tall);
}

TYPED_TEST(FlipTypedTest, VerticalKeepsEmptyImageEmpty) {
    using P = TypeParam;
    const img::Flip flip{img::Axis::vertical};

    EXPECT_TRUE(flip(img::Image<P>{}).empty());
}

TYPED_TEST(FlipTypedTest, VerticalReversesSingleColumn1x5Image) {
    using P = TypeParam;
    const img::Flip flip{img::Axis::vertical};

    // Edge case: odd height, so the middle pixel (id 2) stays in place
    const auto src = image_from_ids<P>(1, 5, {0, 1, 2, 3, 4});
    const auto expected = image_from_ids<P>(1, 5, {4, 3, 2, 1, 0});

    EXPECT_EQ(flip(src), expected);
}

} // namespace
