#include "img/filters/transform.h"
#include "img/image.h"
#include "img/pipeline.h"
#include "img/pixel.h"
#include "img/types.h"

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <new>
#include <vector>

#include <gtest/gtest.h>

// counts heap allocations, so a test can check how many images an
// expression creates
namespace {
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
std::size_t allocation_count = 0;
} // namespace

// A replacement operator new has to allocate raw memory itself. Every
// non-aligned form is replaced, so memory from any of them is freed by a
// matching operator delete (sanitizers report mixed pairs).
// NOLINTBEGIN(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)
namespace {
void* counted_malloc(std::size_t size) noexcept {
    ++allocation_count;
    return std::malloc(size == 0 ? 1 : size);
}

// false when a tool such as Valgrind replaces operator new itself, so the
// counter never runs
bool allocation_counter_works() {
    const std::size_t before = allocation_count;
    void* volatile probe = ::operator new(1);
    ::operator delete(probe);
    return allocation_count != before;
}
} // namespace

void* operator new(std::size_t size) {
    if (void* p = counted_malloc(size)) {
        return p;
    }
    throw std::bad_alloc{};
}

void* operator new[](std::size_t size) {
    if (void* p = counted_malloc(size)) {
        return p;
    }
    throw std::bad_alloc{};
}

void* operator new(std::size_t size, const std::nothrow_t& /*tag*/) noexcept {
    return counted_malloc(size);
}

void* operator new[](std::size_t size, const std::nothrow_t& /*tag*/) noexcept {
    return counted_malloc(size);
}

void operator delete(void* p) noexcept { std::free(p); }

void operator delete[](void* p) noexcept { std::free(p); }

void operator delete(void* p, std::size_t /*size*/) noexcept { std::free(p); }

void operator delete[](void* p, std::size_t /*size*/) noexcept { std::free(p); }

void operator delete(void* p, const std::nothrow_t& /*tag*/) noexcept { std::free(p); }

void operator delete[](void* p, const std::nothrow_t& /*tag*/) noexcept { std::free(p); }
// NOLINTEND(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)

namespace {

// point ops

// RGB -> RGB
struct Invert {
    img::RGB operator()(const img::RGB& p) const {
        return {static_cast<std::uint8_t>(255 - p.r()), static_cast<std::uint8_t>(255 - p.g()),
                static_cast<std::uint8_t>(255 - p.b())};
    }
};

// RGB -> Gray (changes the pixel type)
struct ToGray {
    img::Gray operator()(const img::RGB& p) const {
        return img::Gray{static_cast<std::uint8_t>((p.r() + p.g() + p.b()) / 3)};
    }
};

// any pixel type -> same pixel type
struct Identity {
    template <img::Pixel P> P operator()(const P& p) const { return p; }
};

// image filters

// any Image<P> -> Image<P>
struct IdentityFilter {
    template <img::Pixel P> img::Image<P> operator()(const img::Image<P>& image) const {
        return image;
    }
};

// Image<RGB> -> Image<Gray> (changes the pixel type)
struct ToGrayImage {
    img::Image<img::Gray> operator()(const img::Image<img::RGB>& image) const {
        if (image.empty()) {
            return {};
        }
        img::Image<img::Gray> out(image.width(), image.height());
        for (std::size_t y = 0; y < image.height(); ++y) {
            for (std::size_t x = 0; x < image.width(); ++x) {
                out(x, y) = ToGray{}(image(x, y));
            }
        }
        return out;
    }
};

// types that must be rejected; declared only, never called

struct ReturnsInt {
    int operator()(const img::RGB& p) const;
};

struct NeedsMutablePixel {
    img::RGB operator()(img::RGB& p) const;
};

struct NonConstCall {
    img::RGB operator()(const img::RGB& p);
};

struct FilterReturnsInt {
    int operator()(const img::Image<img::RGB>& image) const;
};

// AnyImage

static_assert(img::AnyImage<img::Image<img::RGB>>);
static_assert(img::AnyImage<img::Image<img::Gray16>>);
static_assert(img::AnyImage<const img::Image<img::Gray>&>);
static_assert(!img::AnyImage<img::RGB>);
static_assert(!img::AnyImage<int>);
static_assert(!img::AnyImage<std::vector<img::RGB>>);

// PointOp

static_assert(img::PointOp<Invert, img::RGB>);
static_assert(img::PointOp<ToGray, img::RGB>);
static_assert(img::PointOp<Identity, img::Gray>);
static_assert(img::PointOp<Identity, img::RGBA>);
static_assert(img::PointOp<Identity, img::Rgb32f>);

static_assert(!img::PointOp<ToGray, img::Gray>);    // wrong input pixel
static_assert(!img::PointOp<ReturnsInt, img::RGB>); // result is not a pixel
static_assert(!img::PointOp<NeedsMutablePixel, img::RGB>);
static_assert(!img::PointOp<NonConstCall, img::RGB>);
static_assert(!img::PointOp<Identity, int>);            // input is not a pixel
static_assert(!img::PointOp<IdentityFilter, img::RGB>); // a filter, not an op
static_assert(!img::PointOp<int, img::RGB>);

// ImageFilter

static_assert(img::ImageFilter<IdentityFilter, img::RGB>);
static_assert(img::ImageFilter<IdentityFilter, img::Gray16>);
static_assert(img::ImageFilter<ToGrayImage, img::RGB>);

static_assert(!img::ImageFilter<ToGrayImage, img::Gray>); // wrong input
static_assert(!img::ImageFilter<FilterReturnsInt, img::RGB>);
static_assert(!img::ImageFilter<Invert, img::RGB>); // an op, not a filter
static_assert(!img::ImageFilter<IdentityFilter, int>);
static_assert(!img::ImageFilter<int, img::RGB>);

TEST(PipelineTestTypes, SampleOpsAndFiltersWork) {
    EXPECT_EQ(Invert{}(img::RGB{0, 100, 255}), (img::RGB{255, 155, 0}));
    EXPECT_EQ(ToGray{}(img::RGB{30, 60, 90}), img::Gray{60});
    EXPECT_EQ(Identity{}(img::Gray{7}), img::Gray{7});

    const img::Image<img::RGB> image(2, 1, img::RGB{30, 60, 90});
    EXPECT_EQ(IdentityFilter{}(image), image);
    EXPECT_EQ(ToGrayImage{}(image), (img::Image<img::Gray>(2, 1, img::Gray{60})));
}

// transform_pixels

// 2x1 image with two different pixels
img::Image<img::RGB> two_pixels() {
    img::Image<img::RGB> image(2, 1);
    image(0, 0) = img::RGB{0, 100, 255};
    image(1, 0) = img::RGB{30, 60, 90};
    return image;
}

TEST(TransformPixelsTest, AppliesOpToEveryPixel) {
    img::Image<img::RGB> expected(2, 1);
    expected(0, 0) = img::RGB{255, 155, 0};
    expected(1, 0) = img::RGB{225, 195, 165};

    EXPECT_EQ(img::transform_pixels(two_pixels(), Invert{}), expected);
}

TEST(TransformPixelsTest, KeepsDimensions) {
    const auto result = img::transform_pixels(img::Image<img::RGB>(3, 2), Invert{});

    EXPECT_EQ(result.width(), 3U);
    EXPECT_EQ(result.height(), 2U);
}

TEST(TransformPixelsTest, ChangesPixelTypeRgbToGray) {
    // (0 + 100 + 255) / 3 = 118 and (30 + 60 + 90) / 3 = 60
    img::Image<img::Gray> expected(2, 1);
    expected(0, 0) = img::Gray{118};
    expected(1, 0) = img::Gray{60};

    EXPECT_EQ(img::transform_pixels(two_pixels(), ToGray{}), expected);
}

TEST(TransformPixelsTest, EmptyImageStaysEmpty) {
    EXPECT_TRUE(img::transform_pixels(img::Image<img::RGB>{}, ToGray{}).empty());
}

// image | op

// true when `image | op` compiles
template <typename I, typename Op>
concept Pipeable = requires(const I& image, const Op& op) { image | op; };

static_assert(Pipeable<img::Image<img::RGB>, Invert>);
static_assert(Pipeable<img::Image<img::RGB>, ToGray>);
static_assert(Pipeable<img::Image<img::Gray16>, Identity>);

static_assert(!Pipeable<img::Image<img::Gray>, ToGray>); // wrong input pixel
static_assert(!Pipeable<img::Image<img::RGB>, ReturnsInt>);
static_assert(!Pipeable<img::Image<img::RGB>, NonConstCall>);

// the result has the op's output pixel type
static_assert(std::same_as<decltype(img::Image<img::RGB>{} | ToGray{}), img::Image<img::Gray>>);
static_assert(std::same_as<decltype(img::Image<img::RGB>{} | Invert{}), img::Image<img::RGB>>);

TEST(PipeOpTest, MatchesTransformPixels) {
    const auto image = two_pixels();

    EXPECT_EQ(image | Invert{}, img::transform_pixels(image, Invert{}));
    EXPECT_EQ(image | ToGray{}, img::transform_pixels(image, ToGray{}));
}

TEST(PipeOpTest, ChainsOps) {
    // inverted pixels are (255, 155, 0) and (225, 195, 165),
    // so gray is 410 / 3 = 136 and 585 / 3 = 195
    img::Image<img::Gray> expected(2, 1);
    expected(0, 0) = img::Gray{136};
    expected(1, 0) = img::Gray{195};

    EXPECT_EQ(two_pixels() | Invert{} | ToGray{}, expected);
}

TEST(PipeOpTest, WorksForOtherPixelTypes) {
    const img::Image<img::Gray16> image(3, 2, img::Gray16{1000});

    EXPECT_EQ(image | Identity{}, image);
}

// image | filter

static_assert(Pipeable<img::Image<img::RGB>, IdentityFilter>);
static_assert(Pipeable<img::Image<img::RGB>, ToGrayImage>);
static_assert(Pipeable<img::Image<img::Gray16>, img::Flip>);

static_assert(!Pipeable<img::Image<img::Gray>, ToGrayImage>); // wrong input
static_assert(!Pipeable<img::Image<img::RGB>, FilterReturnsInt>);

// the result has the filter's output image type
static_assert(
    std::same_as<decltype(img::Image<img::RGB>{} | ToGrayImage{}), img::Image<img::Gray>>);
static_assert(std::same_as<decltype(img::Image<img::RGB>{} | img::Flip{img::Axis::horizontal}),
                           img::Image<img::RGB>>);

TEST(PipeFilterTest, AppliesFilter) {
    const auto image = two_pixels();

    EXPECT_EQ(image | IdentityFilter{}, image);
}

TEST(PipeFilterTest, ChangesPixelTypeRgbToGray) {
    img::Image<img::Gray> expected(2, 1);
    expected(0, 0) = img::Gray{118};
    expected(1, 0) = img::Gray{60};

    EXPECT_EQ(two_pixels() | ToGrayImage{}, expected);
}

TEST(PipeFilterTest, WorksWithFlip) {
    // flipping a 2x1 image swaps its two pixels
    img::Image<img::RGB> expected(2, 1);
    expected(0, 0) = img::RGB{30, 60, 90};
    expected(1, 0) = img::RGB{0, 100, 255};

    EXPECT_EQ(two_pixels() | img::Flip{img::Axis::horizontal}, expected);
}

TEST(PipeFilterTest, ChainsFiltersAndOps) {
    // after the flip, gray is 60 then 118
    img::Image<img::Gray> expected(2, 1);
    expected(0, 0) = img::Gray{60};
    expected(1, 0) = img::Gray{118};

    EXPECT_EQ(two_pixels() | img::Flip{img::Axis::horizontal} | ToGray{}, expected);
}

TEST(PipeFilterTest, GenericLambdaIsTreatedAsPointOp) {
    // q[0] works on a pixel but not on an image, so this only compiles if
    // the lambda is never tried as a filter
    const auto clear_first_channel = [](const auto& p) {
        auto q = p;
        q[0] = 0;
        return q;
    };

    img::Image<img::RGB> expected(2, 1);
    expected(0, 0) = img::RGB{0, 100, 255};
    expected(1, 0) = img::RGB{0, 60, 90};

    EXPECT_EQ(two_pixels() | clear_first_channel, expected);
}

// op | op

// the test ops live outside namespace img, so argument-dependent lookup
// can't find img::operator| for the first `op1 | op2`
using img::operator|;

// true when `a | b` compiles
template <typename A, typename B>
concept Fusable = requires(const A& a, const B& b) { a | b; };

using InvertThenGray = decltype(Invert{} | ToGray{});

static_assert(std::same_as<InvertThenGray, img::FusedPointOp<Invert, ToGray>>);
static_assert(img::PointOp<InvertThenGray, img::RGB>);
static_assert(!img::PointOp<InvertThenGray, img::Gray>); // Invert needs RGB
static_assert(!img::ImageFilter<InvertThenGray, img::RGB>);

// ops that don't fit together are rejected once applied to an image
using GrayThenInvert = decltype(ToGray{} | Invert{});

static_assert(!img::PointOp<GrayThenInvert, img::RGB>);
static_assert(!Pipeable<img::Image<img::RGB>, GrayThenInvert>);

// pixels, enums and `op | image` don't fuse
static_assert(!Fusable<img::RGB, img::RGB>);
static_assert(!Fusable<img::Axis, img::Axis>);
static_assert(!Fusable<Invert, img::Image<img::RGB>>);

TEST(FusedPointOpTest, AppliesFirstOpThenSecond) {
    const auto invert_then_gray = Invert{} | ToGray{};

    // inverted (0, 100, 255) is (255, 155, 0), and 410 / 3 = 136
    EXPECT_EQ(invert_then_gray(img::RGB{0, 100, 255}), img::Gray{136});
}

TEST(FusedPointOpTest, SamePixelsAsChainingOps) {
    const auto image = two_pixels();

    EXPECT_EQ(image | (Invert{} | ToGray{} | Identity{}), image | Invert{} | ToGray{} | Identity{});
}

TEST(FusedPointOpTest, AllocatesOneOutputImage) {
    if (!allocation_counter_works()) {
        GTEST_SKIP() << "allocations are not counted here (e.g. under Valgrind)";
    }

    const auto image = two_pixels();
    const auto fused = Invert{} | ToGray{} | Identity{};

    const std::size_t before_fused = allocation_count;
    const auto fused_result = image | fused;
    const std::size_t fused_allocations = allocation_count - before_fused;

    const std::size_t before_chained = allocation_count;
    const auto chained_result = image | Invert{} | ToGray{} | Identity{};
    const std::size_t chained_allocations = allocation_count - before_chained;

    EXPECT_EQ(fused_result, chained_result);
    EXPECT_EQ(fused_allocations, 1U);
    EXPECT_EQ(chained_allocations, 3U); // one image per op
}

TEST(FusedPointOpTest, EmptyImageStaysEmpty) {
    EXPECT_TRUE((img::Image<img::RGB>{} | (Invert{} | ToGray{})).empty());
}

} // namespace
