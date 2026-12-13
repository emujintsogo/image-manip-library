#include "fast_ops.h"
#include "neuro_display.h"
#include "volume.h"

#include "img/filters/brightness.h"
#include "img/filters/gaussian.h"
#include "img/filters/transform.h"
#include "img/image.h"
#include "img/pipeline.h"
#include "img/pixel.h"
#include "img/types.h"
#include "img/view.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

#include <gtest/gtest.h>

// Tests the proofs of concept in benchmarks/neuro/poc, which back up what the
// presentation says about fixes and next steps.

namespace {

// ---------- fast_ops.h: faster versions have to give the same image ----------

// every pixel different, so a misplaced one shows
template <img::Pixel P> img::Image<P> numbered_image(std::size_t width, std::size_t height) {
    img::Image<P> image(width, height);
    std::size_t n = 0;
    for (P& pixel : image.pixels()) {
        for (std::size_t c = 0; c < P::channels; ++c) {
            pixel[c] = static_cast<typename P::channel_type>(n++);
        }
    }
    return image;
}

template <img::Pixel P> void expect_same_flips(const img::Image<P>& image) {
    for (const img::Axis axis : {img::Axis::horizontal, img::Axis::vertical}) {
        EXPECT_EQ(poc::flip_one_pass(image, axis), image | img::Flip{axis})
            << image.width() << "x" << image.height();
    }
    EXPECT_EQ(poc::flip_vertical_memcpy(image), image | img::Flip{img::Axis::vertical})
        << image.width() << "x" << image.height();
}

TEST(FastFlipTest, MatchesFlipOnEvenOddAndEmptyImages) {
    expect_same_flips(numbered_image<img::RGB>(4, 4));
    expect_same_flips(numbered_image<img::RGB>(5, 3));
    expect_same_flips(numbered_image<img::RGB>(1, 6));
    expect_same_flips(numbered_image<img::RGB>(7, 1));
    expect_same_flips(numbered_image<img::Gray16>(6, 5));
    expect_same_flips(img::Image<img::RGB>{});
}

TEST(BrightnessTableTest, MatchesBrightnessForEveryValueAndAmount) {
    const img::Image<img::Gray> every_value = numbered_image<img::Gray>(256, 1);
    for (const float amount : {-1.0F, -0.3F, 0.0F, 0.1F, 0.5F, 1.0F}) {
        EXPECT_EQ(every_value | poc::BrightnessTable{amount}, every_value | img::Brightness{amount})
            << "amount " << amount;
    }
}

TEST(BrightnessTableTest, LeavesAlphaAlone) {
    const img::RGBA pixel{10, 20, 30, 40};
    EXPECT_EQ(poc::BrightnessTable{0.2F}(pixel), img::Brightness{0.2F}(pixel));
    EXPECT_EQ(poc::BrightnessTable{0.2F}(pixel).a(), 40);
}

// the "19 x 19 pixels in, 1 pixel out" of the pipeline slide
TEST(PipelineSlideTest, BlurWithSigmaThreeReadsNineteenByNineteenPixels) {
    img::Image<img::Rgb32f> dot(31, 31);
    dot(15, 15) = img::Rgb32f{1.0F, 1.0F, 1.0F};

    const img::Image<img::Rgb32f> blurred = dot | img::GaussianBlur{img::Sigma{3.0}};

    for (std::size_t y = 0; y < blurred.height(); ++y) {
        for (std::size_t x = 0; x < blurred.width(); ++x) {
            const bool inside = x >= 6 && x <= 24 && y >= 6 && y <= 24; // 9 to each side
            EXPECT_EQ(blurred(x, y).r() > 0.0F, inside) << x << "," << y;
        }
    }
}

// ---------- volume.h ----------

// 4x3x2, and the voxel at (x, y, z) has the value 100z + 10y + x
poc::Volume<poc::Gray16s> small_volume() {
    poc::Volume<poc::Gray16s> volume(4, 3, 2, {1.0F, 1.5F, 2.0F});
    for (std::size_t i = 0; i < volume.voxels().size(); ++i) {
        volume.voxels()[i] =
            poc::Gray16s{static_cast<std::int16_t>(i / 12 * 100 + i % 12 / 4 * 10 + i % 4)};
    }
    return volume;
}

std::vector<int> values_of(img::ImageView<const poc::Gray16s> view) {
    std::vector<int> values;
    for (std::ptrdiff_t y = 0; y < view.height(); ++y) {
        for (std::ptrdiff_t x = 0; x < view.width(); ++x) {
            values.push_back(view(x, y).v());
        }
    }
    return values;
}

TEST(VolumeTest, SlicesShowTheRightVoxelsInAllThreeDirections) {
    const poc::Volume<poc::Gray16s> volume = small_volume();

    EXPECT_EQ(volume.axial(1).width(), 4);
    EXPECT_EQ(volume.axial(1).height(), 3);
    EXPECT_EQ(values_of(volume.axial(1)),
              (std::vector{100, 101, 102, 103, 110, 111, 112, 113, 120, 121, 122, 123}));

    EXPECT_EQ(volume.coronal(2).width(), 4);
    EXPECT_EQ(volume.coronal(2).height(), 2);
    EXPECT_EQ(values_of(volume.coronal(2)), (std::vector{20, 21, 22, 23, 120, 121, 122, 123}));

    EXPECT_EQ(volume.sagittal(3).width(), 3);
    EXPECT_EQ(volume.sagittal(3).height(), 2);
    EXPECT_EQ(values_of(volume.sagittal(3)), (std::vector{3, 13, 23, 103, 113, 123}));

    // flipping a slice is a view as well: the same voxels, last row first
    EXPECT_EQ(values_of(img::flip_view(volume.coronal(2), img::Axis::vertical)),
              (std::vector{120, 121, 122, 123, 20, 21, 22, 23}));
}

TEST(VolumeTest, SlicesAreViewsNotCopies) {
    poc::Volume<poc::Gray16s> volume = small_volume();
    const auto axial = volume.axial(1);
    const auto coronal = volume.coronal(2);
    const auto sagittal = volume.sagittal(3);

    volume.voxels()[23] = poc::Gray16s{-7}; // voxel (3, 2, 1), which all three contain

    EXPECT_EQ(axial(3, 2).v(), -7);
    EXPECT_EQ(coronal(3, 1).v(), -7);
    EXPECT_EQ(sagittal(2, 1).v(), -7);
}

TEST(VolumeTest, KeepsItsVoxelSpacing) {
    const poc::Spacing spacing = small_volume().spacing();
    EXPECT_EQ(spacing.x_mm, 1.0F);
    EXPECT_EQ(spacing.y_mm, 1.5F);
    EXPECT_EQ(spacing.z_mm, 2.0F);
}

TEST(AutoWindowTest, PercentileMatchesNumpy) {
    const std::vector<std::uint64_t> one_to_four{0, 1, 1, 1, 1};
    EXPECT_DOUBLE_EQ(poc::percentile(one_to_four, 0, 50.0), 2.5);
    EXPECT_DOUBLE_EQ(poc::percentile(one_to_four, 0, 75.0), 3.25);
    EXPECT_DOUBLE_EQ(poc::percentile(one_to_four, 0, 100.0), 4.0);

    std::vector<std::uint64_t> repeated(41, 0); // the values 10, 10, 40
    repeated[10] = 2;
    repeated[40] = 1;
    EXPECT_DOUBLE_EQ(poc::percentile(repeated, 0, 90.0), 34.0);
    EXPECT_THROW(static_cast<void>(poc::percentile(repeated, 41, 50.0)), std::invalid_argument);
}

// expected values: nifti_to_raw.py's rule run in NumPy on the same 1,000 voxels
TEST(AutoWindowTest, MatchesThePythonConverter) {
    poc::Volume<poc::Gray16s> volume(10, 10, 10, {1.0F, 1.0F, 1.0F});
    for (int i = 0; i < 1000; ++i) {
        volume.voxels()[static_cast<std::size_t>(i)] =
            poc::Gray16s{static_cast<std::int16_t>(i * i % 1009 - 5)};
    }

    const poc::Window window = poc::auto_window(volume);

    EXPECT_EQ(window.shift, 10);
    EXPECT_EQ(window.lo, 10);
    EXPECT_EQ(window.hi, 1011);
    EXPECT_EQ(window.head_min, 100);
    EXPECT_EQ(window.negatives, 7U);
}

TEST(SignedDisplayTest, MatchesTheBenchmarkReferenceAndShowsNegativesAsBlack) {
    neuro::Settings s;
    s.shift = 5;
    s.lo = 5.0;
    s.hi = 527.0;
    const std::vector<img::Gray> table = poc::display_table({5, 5, 527, 44, 0}, s.gamma);
    const poc::Lookup lookup{table.data()};

    for (int raw = -32768; raw <= 32767; ++raw) {
        const auto clipped = static_cast<std::uint16_t>(std::max(raw, 0));
        ASSERT_EQ(lookup(poc::Gray16s{static_cast<std::int16_t>(raw)}).v(),
                  neuro::display_exact(clipped, true, s))
            << "raw " << raw;
    }
    EXPECT_EQ(lookup(poc::Gray16s{-1000}).v(), 0);
}

} // namespace
