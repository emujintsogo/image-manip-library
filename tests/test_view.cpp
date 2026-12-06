#include "img/view.h"

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <type_traits>

#include <gtest/gtest.h>

namespace {

static_assert(!std::constructible_from<img::ImageView<const img::RGB>, img::Image<img::RGB>&&>);
static_assert(
    !std::constructible_from<img::ImageView<const img::RGB>, const img::Image<img::RGB>&&>);
static_assert(!std::constructible_from<img::ImageView<img::RGB>, img::Image<img::RGB>&&>);
static_assert(!std::constructible_from<img::ImageView<img::RGB>, const img::Image<img::RGB>&>);

static_assert(std::convertible_to<img::Image<img::RGB>&, img::ImageView<img::RGB>>);
static_assert(std::convertible_to<img::Image<img::RGB>&, img::ImageView<const img::RGB>>);
static_assert(std::convertible_to<const img::Image<img::RGB>&, img::ImageView<const img::RGB>>);
static_assert(std::convertible_to<img::ImageView<img::RGB>, img::ImageView<const img::RGB>>);
static_assert(!std::convertible_to<img::ImageView<const img::RGB>, img::ImageView<img::RGB>>);

static_assert(std::is_trivially_copyable_v<img::ImageView<img::RGB>>);
static_assert(std::is_trivially_copyable_v<img::ImageView<const img::RGB>>);

template <typename T>
concept CanFlipView =
    requires(T&& t) { img::flip_view(std::forward<T>(t), img::Axis::horizontal); };

template <typename T>
concept CanRotate90View =
    requires(T&& t) { img::rotate90_view(std::forward<T>(t), img::Direction::clockwise); };

template <typename T>
concept CanSubview = requires(T&& t) { img::subview(std::forward<T>(t), 0, 0, 1, 1); };

static_assert(CanFlipView<img::Image<img::RGB>&>);
static_assert(CanFlipView<const img::Image<img::RGB>&>);
static_assert(!CanFlipView<img::Image<img::RGB>&&>);
static_assert(!CanFlipView<const img::Image<img::RGB>&&>);

static_assert(CanRotate90View<img::Image<img::RGB>&>);
static_assert(CanRotate90View<const img::Image<img::RGB>&>);
static_assert(!CanRotate90View<img::Image<img::RGB>&&>);
static_assert(!CanRotate90View<const img::Image<img::RGB>&&>);

static_assert(CanSubview<img::Image<img::RGB>&>);
static_assert(CanSubview<const img::Image<img::RGB>&>);
static_assert(!CanSubview<img::Image<img::RGB>&&>);
static_assert(!CanSubview<const img::Image<img::RGB>&&>);

constexpr bool check_constexpr_views() {
    constexpr std::array<img::Gray, 6> buf = {
        img::Gray{1}, img::Gray{2}, img::Gray{3}, img::Gray{4}, img::Gray{5}, img::Gray{6},
    };
    const img::ImageView<const img::Gray> view(buf.data(), 3, 2);
    const auto flipped = img::flip_view(view, img::Axis::horizontal);
    const auto rotated = img::rotate90_view(view, img::Direction::clockwise);
    const auto sub = view.subview(1, 0, 2, 2);
    return flipped(0, 0) == img::Gray{3} && flipped(2, 1) == img::Gray{4} && rotated.width() == 2 &&
           rotated.height() == 3 && rotated(0, 0) == img::Gray{4} &&
           rotated(1, 2) == img::Gray{3} && sub(0, 0) == img::Gray{2} && sub(1, 1) == img::Gray{6};
}

static_assert(check_constexpr_views());

template <typename P> P make_pixel(std::uint8_t tag);

template <> img::Gray make_pixel<img::Gray>(std::uint8_t tag) { return img::Gray{tag}; }

template <> img::Gray16 make_pixel<img::Gray16>(std::uint8_t tag) {
    return img::Gray16{static_cast<std::uint16_t>(tag * 100U)};
}

template <> img::RGB make_pixel<img::RGB>(std::uint8_t tag) {
    return img::RGB{tag, static_cast<std::uint8_t>(tag + 10U),
                    static_cast<std::uint8_t>(tag + 20U)};
}

template <> img::RGBA make_pixel<img::RGBA>(std::uint8_t tag) {
    return img::RGBA{tag, static_cast<std::uint8_t>(tag + 10U),
                     static_cast<std::uint8_t>(tag + 20U), 200U};
}

template <> img::Rgb32f make_pixel<img::Rgb32f>(std::uint8_t tag) {
    const auto f = static_cast<float>(tag);
    return img::Rgb32f{f, f + 0.25F, f + 0.5F};
}

template <typename P> img::Image<P> make_3x2_image() {
    img::Image<P> image(3, 2);
    std::uint8_t tag = 1;
    for (std::size_t y = 0; y < 2; ++y) {
        for (std::size_t x = 0; x < 3; ++x) {
            image(x, y) = make_pixel<P>(tag++);
        }
    }
    return image;
}

template <typename P>
P read_pixel_through_const_view(img::ImageView<const P> view, std::ptrdiff_t x, std::ptrdiff_t y) {
    return view.at(x, y);
}

template <typename P>
void write_pixel_through_mutable_view(img::ImageView<P> view, std::ptrdiff_t x, std::ptrdiff_t y,
                                      P value) {
    view.at(x, y) = value;
}

template <typename P> class ImageViewTypedTest : public ::testing::Test {};

using PixelTypes = ::testing::Types<img::Gray, img::RGB, img::RGBA, img::Gray16, img::Rgb32f>;
TYPED_TEST_SUITE(ImageViewTypedTest, PixelTypes);

TYPED_TEST(ImageViewTypedTest, DefaultAndEmptyViews) {
    using P = TypeParam;
    const img::ImageView<P> empty_view;

    EXPECT_TRUE(empty_view.empty());
    EXPECT_EQ(empty_view.width(), 0);
    EXPECT_EQ(empty_view.height(), 0);
    EXPECT_EQ(empty_view.stride_x(), 0);
    EXPECT_EQ(empty_view.stride_y(), 0);
    EXPECT_EQ(empty_view.size(), 0U);
    EXPECT_EQ(empty_view.data(), nullptr);
    EXPECT_TRUE(empty_view.is_contiguous());
    EXPECT_THROW(static_cast<void>(empty_view.at(0, 0)), std::out_of_range);

    img::Image<P> empty_image;
    const img::ImageView<P> from_empty(empty_image);
    EXPECT_TRUE(from_empty.empty());
    EXPECT_EQ(from_empty.data(), nullptr);

    const auto flipped = img::flip_view(from_empty, img::Axis::horizontal);
    const auto rotated = img::rotate90_view(from_empty, img::Direction::clockwise);
    const auto sub = from_empty.subview(0, 0, 0, 0);
    EXPECT_TRUE(flipped.empty());
    EXPECT_TRUE(rotated.empty());
    EXPECT_TRUE(sub.empty());
    EXPECT_TRUE(img::materialize(from_empty).empty());
}

TYPED_TEST(ImageViewTypedTest, ImplicitConversionFromImageLvalues) {
    using P = TypeParam;
    auto image = make_3x2_image<P>();
    const auto& const_image = image;

    EXPECT_EQ(read_pixel_through_const_view<P>(image, 2, 1), make_pixel<P>(6));
    EXPECT_EQ(read_pixel_through_const_view<P>(const_image, 1, 0), make_pixel<P>(2));

    const P replacement = make_pixel<P>(99);
    write_pixel_through_mutable_view<P>(image, 0, 1, replacement);
    EXPECT_EQ(image(0, 1), replacement);

    img::ImageView mutable_view(image);
    img::ImageView const_view(const_image);
    static_assert(std::same_as<decltype(mutable_view), img::ImageView<P>>);
    static_assert(std::same_as<decltype(const_view), img::ImageView<const P>>);

    EXPECT_EQ(mutable_view.width(), 3);
    EXPECT_EQ(mutable_view.height(), 2);
    EXPECT_EQ(mutable_view.stride_x(), 1);
    EXPECT_EQ(mutable_view.stride_y(), 3);
    EXPECT_TRUE(mutable_view.is_contiguous());

    const img::ImageView<const P> promoted = mutable_view;
    EXPECT_EQ(promoted(0, 1), replacement);
}

TYPED_TEST(ImageViewTypedTest, OutOfBoundsThrows) {
    using P = TypeParam;
    auto image = make_3x2_image<P>();
    const img::ImageView<const P> view(image);

    EXPECT_THROW(static_cast<void>(view.at(-1, 0)), std::out_of_range);
    EXPECT_THROW(static_cast<void>(view.at(0, -1)), std::out_of_range);
    EXPECT_THROW(static_cast<void>(view.at(3, 0)), std::out_of_range);
    EXPECT_THROW(static_cast<void>(view.at(0, 2)), std::out_of_range);
}

TYPED_TEST(ImageViewTypedTest, FlipViewAllPositionsAndInvolution) {
    using P = TypeParam;
    const auto image = make_3x2_image<P>();

    const auto h = img::flip_view(image, img::Axis::horizontal);
    ASSERT_EQ(h.width(), 3);
    ASSERT_EQ(h.height(), 2);
    EXPECT_EQ(h(0, 0), make_pixel<P>(3));
    EXPECT_EQ(h(1, 0), make_pixel<P>(2));
    EXPECT_EQ(h(2, 0), make_pixel<P>(1));
    EXPECT_EQ(h(0, 1), make_pixel<P>(6));
    EXPECT_EQ(h(1, 1), make_pixel<P>(5));
    EXPECT_EQ(h(2, 1), make_pixel<P>(4));

    const auto v = img::flip_view(image, img::Axis::vertical);
    ASSERT_EQ(v.width(), 3);
    ASSERT_EQ(v.height(), 2);
    EXPECT_EQ(v(0, 0), make_pixel<P>(4));
    EXPECT_EQ(v(1, 0), make_pixel<P>(5));
    EXPECT_EQ(v(2, 0), make_pixel<P>(6));
    EXPECT_EQ(v(0, 1), make_pixel<P>(1));
    EXPECT_EQ(v(1, 1), make_pixel<P>(2));
    EXPECT_EQ(v(2, 1), make_pixel<P>(3));

    EXPECT_EQ(img::materialize(img::flip_view(h, img::Axis::horizontal)), image);
    EXPECT_EQ(img::materialize(img::flip_view(v, img::Axis::vertical)), image);
}

TYPED_TEST(ImageViewTypedTest, Rotate90View3x2And1x5AndGroupIdentities) {
    using P = TypeParam;
    const auto image = make_3x2_image<P>();

    const auto cw = img::rotate90_view(image, img::Direction::clockwise);
    ASSERT_EQ(cw.width(), 2);
    ASSERT_EQ(cw.height(), 3);
    EXPECT_EQ(cw(0, 0), make_pixel<P>(4));
    EXPECT_EQ(cw(1, 0), make_pixel<P>(1));
    EXPECT_EQ(cw(0, 1), make_pixel<P>(5));
    EXPECT_EQ(cw(1, 1), make_pixel<P>(2));
    EXPECT_EQ(cw(0, 2), make_pixel<P>(6));
    EXPECT_EQ(cw(1, 2), make_pixel<P>(3));

    const auto ccw = img::rotate90_view(image, img::Direction::counterclockwise);
    ASSERT_EQ(ccw.width(), 2);
    ASSERT_EQ(ccw.height(), 3);
    EXPECT_EQ(ccw(0, 0), make_pixel<P>(3));
    EXPECT_EQ(ccw(1, 0), make_pixel<P>(6));
    EXPECT_EQ(ccw(0, 1), make_pixel<P>(2));
    EXPECT_EQ(ccw(1, 1), make_pixel<P>(5));
    EXPECT_EQ(ccw(0, 2), make_pixel<P>(1));
    EXPECT_EQ(ccw(1, 2), make_pixel<P>(4));

    const auto cw2 = img::rotate90_view(cw, img::Direction::clockwise);
    const auto cw3 = img::rotate90_view(cw2, img::Direction::clockwise);
    const auto cw4 = img::rotate90_view(cw3, img::Direction::clockwise);
    EXPECT_EQ(img::materialize(cw4), image);

    EXPECT_EQ(img::materialize(img::rotate90_view(cw, img::Direction::counterclockwise)), image);

    const auto hv =
        img::flip_view(img::flip_view(image, img::Axis::horizontal), img::Axis::vertical);
    EXPECT_EQ(img::materialize(cw2), img::materialize(hv));

    img::Image<P> tall(1, 5);
    for (std::size_t y = 0; y < 5; ++y) {
        tall(0, y) = make_pixel<P>(static_cast<std::uint8_t>(y + 10U));
    }
    const auto tall_cw = img::rotate90_view(tall, img::Direction::clockwise);
    ASSERT_EQ(tall_cw.width(), 5);
    ASSERT_EQ(tall_cw.height(), 1);
    for (std::ptrdiff_t x = 0; x < 5; ++x) {
        EXPECT_EQ(tall_cw(x, 0), make_pixel<P>(static_cast<std::uint8_t>(14 - x)));
    }
    const auto tall_ccw = img::rotate90_view(tall, img::Direction::counterclockwise);
    ASSERT_EQ(tall_ccw.width(), 5);
    ASSERT_EQ(tall_ccw.height(), 1);
    for (std::ptrdiff_t x = 0; x < 5; ++x) {
        EXPECT_EQ(tall_ccw(x, 0), make_pixel<P>(static_cast<std::uint8_t>(10 + x)));
    }
}

TEST(ImageViewMutationTest, MutableSubviewAndFlipViewUpdateUnderlyingImage) {
    auto image = make_3x2_image<img::RGB>();

    auto sub = img::subview(image, 1, 0, 2, 2);
    ASSERT_EQ(sub.width(), 2);
    ASSERT_EQ(sub.height(), 2);
    const img::RGB sub_color{200, 100, 50};
    sub(1, 1) = sub_color;
    EXPECT_EQ(image(2, 1), sub_color);

    auto hflip = img::flip_view(image, img::Axis::horizontal);
    const img::RGB hflip_color{11, 22, 33};
    hflip(0, 0) = hflip_color;
    EXPECT_EQ(image(2, 0), hflip_color);

    auto vflip = img::flip_view(image, img::Axis::vertical);
    const img::RGB vflip_color{44, 55, 66};
    vflip(1, 0) = vflip_color;
    EXPECT_EQ(image(1, 1), vflip_color);

    auto rot = img::rotate90_view(image, img::Direction::clockwise);
    const img::RGB rot_color{77, 88, 99};
    rot(0, 0) = rot_color;
    EXPECT_EQ(image(0, 1), rot_color);
}

TEST(ImageViewExternalBufferTest, WrapStdArrayRotate90AndMaterialize) {
    const std::array<img::RGB, 6> buffer = {
        img::RGB{1, 2, 3},    img::RGB{4, 5, 6},    img::RGB{7, 8, 9},
        img::RGB{10, 11, 12}, img::RGB{13, 14, 15}, img::RGB{16, 17, 18},
    };

    const img::ImageView<const img::RGB> view(buffer.data(), 3, 2, 3);
    const auto rotated_view = img::rotate90_view(view, img::Direction::clockwise);
    const img::Image<img::RGB> materialized = img::materialize(rotated_view);

    ASSERT_EQ(materialized.width(), 2U);
    ASSERT_EQ(materialized.height(), 3U);
    EXPECT_EQ(materialized(0, 0), buffer.at(3));
    EXPECT_EQ(materialized(1, 0), buffer.at(0));
    EXPECT_EQ(materialized(0, 1), buffer.at(4));
    EXPECT_EQ(materialized(1, 1), buffer.at(1));
    EXPECT_EQ(materialized(0, 2), buffer.at(5));
    EXPECT_EQ(materialized(1, 2), buffer.at(2));
}

TEST(ImageViewExternalBufferTest, PaddedRowStrideAndNegativeRowStride) {
    std::array<img::Gray, 10> padded = {
        img::Gray{1}, img::Gray{2}, img::Gray{3}, img::Gray{99}, img::Gray{99},
        img::Gray{4}, img::Gray{5}, img::Gray{6}, img::Gray{99}, img::Gray{99},
    };

    const img::ImageView<const img::Gray> padded_view(padded.data(), 3, 2, 5);
    EXPECT_FALSE(padded_view.is_contiguous());
    const auto tight = img::materialize(padded_view);
    ASSERT_EQ(tight.width(), 3U);
    ASSERT_EQ(tight.height(), 2U);
    EXPECT_EQ(tight(0, 0), img::Gray{1});
    EXPECT_EQ(tight(2, 0), img::Gray{3});
    EXPECT_EQ(tight(0, 1), img::Gray{4});
    EXPECT_EQ(tight(2, 1), img::Gray{6});

    std::array<img::Gray, 6> bottom_up = {
        img::Gray{4}, img::Gray{5}, img::Gray{6}, img::Gray{1}, img::Gray{2}, img::Gray{3},
    };
    const img::ImageView<const img::Gray> top_down(&bottom_up.at(3), 3, 2, -3);
    EXPECT_EQ(top_down(0, 0), img::Gray{1});
    EXPECT_EQ(top_down(2, 0), img::Gray{3});
    EXPECT_EQ(top_down(0, 1), img::Gray{4});
    EXPECT_EQ(top_down(2, 1), img::Gray{6});
}

TEST(ImageViewValidationTest, InvalidRawConstructorArgumentsThrow) {
    std::array<img::Gray, 4> buf{};

    EXPECT_THROW(static_cast<void>(img::ImageView<img::Gray>(buf.data(), -1, 2)),
                 std::invalid_argument);
    EXPECT_THROW(static_cast<void>(img::ImageView<img::Gray>(buf.data(), 2, -1)),
                 std::invalid_argument);
    EXPECT_THROW(static_cast<void>(img::ImageView<img::Gray>(buf.data(), 0, 2)),
                 std::invalid_argument);
    EXPECT_THROW(static_cast<void>(img::ImageView<img::Gray>(buf.data(), 2, 0)),
                 std::invalid_argument);
    EXPECT_THROW(static_cast<void>(img::ImageView<img::Gray>(nullptr, 2, 2)),
                 std::invalid_argument);

    const img::ImageView<img::Gray> empty_raw(nullptr, 0, 0, 0);
    EXPECT_TRUE(empty_raw.empty());

    // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange)
    const auto invalid_axis = static_cast<img::Axis>(99);
    // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange)
    const auto invalid_dir = static_cast<img::Direction>(99);
    EXPECT_THROW(static_cast<void>(img::flip_view(empty_raw, invalid_axis)), std::invalid_argument);
    EXPECT_THROW(static_cast<void>(img::rotate90_view(empty_raw, invalid_dir)),
                 std::invalid_argument);
}

TEST(ImageViewSubviewTest, NestedSubviewsAndBoundsValidation) {
    img::Image<img::Gray> image(4, 4);
    for (std::size_t y = 0; y < 4; ++y) {
        for (std::size_t x = 0; x < 4; ++x) {
            image(x, y) = img::Gray{static_cast<std::uint8_t>(y * 4U + x)};
        }
    }

    const img::ImageView<const img::Gray> full(image);
    const auto outer = full.subview(1, 1, 3, 3);
    const auto inner = outer.subview(1, 1, 2, 2);
    const auto mat = img::materialize(inner);

    ASSERT_EQ(mat.width(), 2U);
    ASSERT_EQ(mat.height(), 2U);
    EXPECT_EQ(mat(0, 0), img::Gray{10});
    EXPECT_EQ(mat(1, 0), img::Gray{11});
    EXPECT_EQ(mat(0, 1), img::Gray{14});
    EXPECT_EQ(mat(1, 1), img::Gray{15});

    const auto flipped_sub = img::flip_view(full, img::Axis::horizontal).subview(0, 0, 2, 2);
    EXPECT_EQ(flipped_sub(0, 0), img::Gray{3});
    EXPECT_EQ(flipped_sub(1, 0), img::Gray{2});
    EXPECT_EQ(flipped_sub(0, 1), img::Gray{7});
    EXPECT_EQ(flipped_sub(1, 1), img::Gray{6});

    EXPECT_TRUE(full.subview(4, 4, 0, 0).empty());

    EXPECT_THROW(static_cast<void>(full.subview(-1, 0, 2, 2)), std::out_of_range);
    EXPECT_THROW(static_cast<void>(full.subview(0, -1, 2, 2)), std::out_of_range);
    EXPECT_THROW(static_cast<void>(full.subview(0, 0, -1, 2)), std::out_of_range);
    EXPECT_THROW(static_cast<void>(full.subview(3, 0, 2, 2)), std::out_of_range);
    EXPECT_THROW(static_cast<void>(full.subview(0, 3, 2, 2)), std::out_of_range);
    EXPECT_THROW(static_cast<void>(full.subview(1, 1, 0, 2)), std::invalid_argument);
    EXPECT_THROW(static_cast<void>(full.subview(1, 1, 2, 0)), std::invalid_argument);
}

} // namespace
