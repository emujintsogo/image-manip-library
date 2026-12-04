#include "img/image.h"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <utility>

#include <gtest/gtest.h>

namespace {

static_assert(img::Pixel<img::Gray>);
static_assert(img::Pixel<img::Gray16>);
static_assert(img::Pixel<img::RGB>);
static_assert(img::Pixel<img::RGBA>);
static_assert(img::Pixel<img::Rgb32f>);

static_assert(img::BytePixel<img::Gray>);
static_assert(img::BytePixel<img::RGB>);
static_assert(img::BytePixel<img::RGBA>);
static_assert(!img::BytePixel<img::Gray16>);
static_assert(!img::BytePixel<img::Rgb32f>);

static_assert(!img::RgbPixel<img::Gray>);
static_assert(!img::RgbPixel<img::Gray16>);
static_assert(img::RgbPixel<img::RGB>);
static_assert(img::RgbPixel<img::RGBA>);
static_assert(img::RgbPixel<img::Rgb32f>);

static_assert(!img::AlphaPixel<img::Gray>);
static_assert(!img::AlphaPixel<img::Gray16>);
static_assert(!img::AlphaPixel<img::RGB>);
static_assert(img::AlphaPixel<img::RGBA>);
static_assert(!img::AlphaPixel<img::Rgb32f>);

static_assert(img::color_channels_v<img::Gray> == 1);
static_assert(img::color_channels_v<img::Gray16> == 1);
static_assert(img::color_channels_v<img::RGB> == 3);
static_assert(img::color_channels_v<img::RGBA> == 3);
static_assert(img::color_channels_v<img::Rgb32f> == 3);

static_assert(!img::Pixel<int>);

struct PolyPixel {
    using channel_type = std::uint8_t;
    static constexpr std::size_t channels = 1;

    std::uint8_t value{0};

    PolyPixel() = default;
    PolyPixel(const PolyPixel&) = default;
    PolyPixel& operator=(const PolyPixel&) = default;
    PolyPixel(PolyPixel&&) = default;
    PolyPixel& operator=(PolyPixel&&) = default;
    virtual ~PolyPixel() = default;

    std::uint8_t& operator[](std::size_t) noexcept { return value; }
    const std::uint8_t& operator[](std::size_t) const noexcept { return value; }
    bool operator==(const PolyPixel&) const = default;
};

static_assert(PolyPixel::channels == 1);
static_assert(!img::Pixel<PolyPixel>);

struct PaddedPixel {
    using channel_type = std::uint8_t;
    static constexpr std::size_t channels = 2;

    std::uint8_t a{0};
    std::uint32_t b{0};

    std::uint8_t& operator[](std::size_t) noexcept { return a; }
    const std::uint8_t& operator[](std::size_t) const noexcept { return a; }
    bool operator==(const PaddedPixel&) const = default;
};

static_assert(sizeof(PaddedPixel) >
              PaddedPixel::channels * sizeof(PaddedPixel::channel_type));
static_assert(!img::Pixel<PaddedPixel>);

template <typename P>
P make_sample_pixel();

template <>
img::Gray make_sample_pixel<img::Gray>() {
    return img::Gray{42};
}

template <>
img::RGB make_sample_pixel<img::RGB>() {
    return img::RGB{10, 20, 30};
}

template <>
img::RGBA make_sample_pixel<img::RGBA>() {
    return img::RGBA{10, 20, 30, 128};
}

template <>
img::Gray16 make_sample_pixel<img::Gray16>() {
    return img::Gray16{1000};
}

template <>
img::Rgb32f make_sample_pixel<img::Rgb32f>() {
    return img::Rgb32f{0.25F, 0.5F, 0.75F};
}

template <typename P>
P make_alt_pixel();

template <>
img::Gray make_alt_pixel<img::Gray>() {
    return img::Gray{200};
}

template <>
img::RGB make_alt_pixel<img::RGB>() {
    return img::RGB{255, 128, 64};
}

template <>
img::RGBA make_alt_pixel<img::RGBA>() {
    return img::RGBA{255, 128, 64, 32};
}

template <>
img::Gray16 make_alt_pixel<img::Gray16>() {
    return img::Gray16{65000};
}

template <>
img::Rgb32f make_alt_pixel<img::Rgb32f>() {
    return img::Rgb32f{1.0F, 0.0F, 0.5F};
}

template <typename P>
class ImageTypedTest : public ::testing::Test {};

using PixelTypes =
    ::testing::Types<img::Gray, img::RGB, img::RGBA, img::Gray16, img::Rgb32f>;
TYPED_TEST_SUITE(ImageTypedTest, PixelTypes);

TYPED_TEST(ImageTypedTest, DefaultConstructedIsEmpty) {
    using P = TypeParam;
    img::Image<P> image;

    EXPECT_TRUE(image.empty());
    EXPECT_EQ(image.width(), 0U);
    EXPECT_EQ(image.height(), 0U);
    EXPECT_EQ(image.size(), 0U);
    EXPECT_TRUE(image.pixels().empty());
    EXPECT_THROW(static_cast<void>(image.at(0, 0)), std::out_of_range);
    EXPECT_THROW(static_cast<void>(image.row(0)), std::out_of_range);
}

TYPED_TEST(ImageTypedTest, DimensionsAndDefaultFill) {
    using P = TypeParam;
    const img::Image<P> image(4, 3);

    EXPECT_FALSE(image.empty());
    EXPECT_EQ(image.width(), 4U);
    EXPECT_EQ(image.height(), 3U);
    EXPECT_EQ(image.size(), 12U);

    for (std::size_t y = 0; y < image.height(); ++y) {
        for (std::size_t x = 0; x < image.width(); ++x) {
            EXPECT_EQ(image.at(x, y), P{});
            EXPECT_EQ(image(x, y), P{});
        }
    }
}

TYPED_TEST(ImageTypedTest, CustomFill) {
    using P = TypeParam;
    const P fill = make_sample_pixel<P>();
    const img::Image<P> image(3, 2, fill);

    EXPECT_EQ(image.width(), 3U);
    EXPECT_EQ(image.height(), 2U);
    EXPECT_EQ(image.size(), 6U);

    for (const P& pixel : image.pixels()) {
        EXPECT_EQ(pixel, fill);
    }
}

TYPED_TEST(ImageTypedTest, AtAndCallOperatorReadWrite) {
    using P = TypeParam;
    const P sample = make_sample_pixel<P>();
    const P alt = make_alt_pixel<P>();
    img::Image<P> image(3, 2);

    image.at(1, 0) = sample;
    image(2, 1) = alt;

    const auto& const_image = image;
    EXPECT_EQ(const_image.at(1, 0), sample);
    EXPECT_EQ(const_image(1, 0), sample);
    EXPECT_EQ(const_image.at(2, 1), alt);
    EXPECT_EQ(const_image(2, 1), alt);
    EXPECT_EQ(const_image.at(0, 0), P{});

    EXPECT_EQ(const_image.pixels()[0 * 3 + 1], sample);
    EXPECT_EQ(const_image.pixels()[1 * 3 + 2], alt);
    EXPECT_EQ(const_image.data(), const_image.pixels().data());
}

TYPED_TEST(ImageTypedTest, RowSpans) {
    using P = TypeParam;
    const P sample = make_sample_pixel<P>();
    img::Image<P> image(4, 3);

    auto row1 = image.row(1);
    ASSERT_EQ(row1.size(), 4U);
    row1[2] = sample;

    EXPECT_EQ(image.at(2, 1), sample);

    const auto& const_image = image;
    auto const_row1 = const_image.row(1);
    ASSERT_EQ(const_row1.size(), 4U);
    EXPECT_EQ(const_row1[2], sample);
    EXPECT_EQ(const_row1[0], P{});
}

TYPED_TEST(ImageTypedTest, EqualityComparison) {
    using P = TypeParam;
    const P sample = make_sample_pixel<P>();
    const P alt = make_alt_pixel<P>();

    img::Image<P> a(2, 3, sample);
    img::Image<P> b(2, 3, sample);
    EXPECT_EQ(a, b);

    b.at(1, 2) = alt;
    EXPECT_NE(a, b);

    img::Image<P> different_dims(3, 2, sample);
    EXPECT_NE(a, different_dims);
}

TYPED_TEST(ImageTypedTest, InvalidDimensionsThrow) {
    using P = TypeParam;

    EXPECT_THROW(static_cast<void>(img::Image<P>(0, 2)), std::invalid_argument);
    EXPECT_THROW(static_cast<void>(img::Image<P>(2, 0)), std::invalid_argument);
    EXPECT_THROW(static_cast<void>(img::Image<P>(0, 0)), std::invalid_argument);
}

TYPED_TEST(ImageTypedTest, OverflowDimensionsThrow) {
    using P = TypeParam;
    constexpr std::size_t max_sz = std::numeric_limits<std::size_t>::max();

    EXPECT_THROW(static_cast<void>(img::Image<P>(max_sz, 2)),
                 std::length_error);
    EXPECT_THROW(static_cast<void>(img::Image<P>(2, max_sz)),
                 std::length_error);
}

TYPED_TEST(ImageTypedTest, OutOfBoundsThrows) {
    using P = TypeParam;
    img::Image<P> image(3, 2);
    const auto& const_image = image;

    EXPECT_THROW(static_cast<void>(image.at(3, 0)), std::out_of_range);
    EXPECT_THROW(static_cast<void>(image.at(0, 2)), std::out_of_range);
    EXPECT_THROW(static_cast<void>(image.row(2)), std::out_of_range);

    EXPECT_THROW(static_cast<void>(const_image.at(3, 0)), std::out_of_range);
    EXPECT_THROW(static_cast<void>(const_image.at(0, 2)), std::out_of_range);
    EXPECT_THROW(static_cast<void>(const_image.row(2)), std::out_of_range);
}

TEST(ImageMoveTest, MoveConstructionPreservesMovedFromInvariant) {
    img::Image<img::RGB> src(3, 2, img::RGB{10, 20, 30});
    src.at(2, 1) = img::RGB{100, 150, 200};
    const auto expected = src;

    auto dst = std::move(src);

    EXPECT_TRUE(src.empty()); // NOLINT(bugprone-use-after-move)
    EXPECT_EQ(src.width(), 0U); // NOLINT(bugprone-use-after-move)
    EXPECT_EQ(src.height(), 0U); // NOLINT(bugprone-use-after-move)
    EXPECT_EQ(src.size(), 0U); // NOLINT(bugprone-use-after-move)
    EXPECT_EQ(src, img::Image<img::RGB>{}); // NOLINT(bugprone-use-after-move)
    EXPECT_THROW(static_cast<void>(src.at(0, 0)), // NOLINT(bugprone-use-after-move)
                 std::out_of_range);

    EXPECT_EQ(dst.width(), 3U);
    EXPECT_EQ(dst.height(), 2U);
    EXPECT_EQ(dst, expected);
    EXPECT_EQ(dst.at(2, 1), (img::RGB{100, 150, 200}));
}

TEST(ImageMoveTest, MoveAssignmentPreservesMovedFromInvariant) {
    img::Image<img::RGB> src(4, 2, img::RGB{5, 15, 25});
    src.at(1, 1) = img::RGB{7, 8, 9};
    const auto expected = src;

    img::Image<img::RGB> dst(2, 2, img::RGB{1, 2, 3});
    dst = std::move(src);

    EXPECT_TRUE(src.empty()); // NOLINT(bugprone-use-after-move)
    EXPECT_EQ(src.width(), 0U); // NOLINT(bugprone-use-after-move)
    EXPECT_EQ(src.height(), 0U); // NOLINT(bugprone-use-after-move)
    EXPECT_EQ(src.size(), 0U); // NOLINT(bugprone-use-after-move)
    EXPECT_EQ(src, img::Image<img::RGB>{}); // NOLINT(bugprone-use-after-move)
    EXPECT_THROW(static_cast<void>(src.at(0, 0)), // NOLINT(bugprone-use-after-move)
                 std::out_of_range);

    EXPECT_EQ(dst.width(), 4U);
    EXPECT_EQ(dst.height(), 2U);
    EXPECT_EQ(dst, expected);
    EXPECT_EQ(dst.at(1, 1), (img::RGB{7, 8, 9}));
}

} // namespace
