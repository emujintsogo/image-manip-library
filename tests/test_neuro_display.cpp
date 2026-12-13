#include "neuro_display.h"

#include "img/filters/brightness.h"
#include "img/image.h"
#include "img/numeric.h"
#include "img/pipeline.h"
#include "img/pixel.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

#include <gtest/gtest.h>

// Tests the parts of the neuroimaging benchmark that don't need OpenCV or the
// downloaded scan. bench_neuro checks OpenCV's own output when it runs.

namespace {

// what nifti_to_raw.py picks for the sub-01 scan
neuro::Settings scan_settings() {
    neuro::Settings s;
    s.shift = 5;
    s.lo = 5.0;
    s.hi = 527.0;
    s.head_min = 44;
    return s;
}

std::vector<neuro::Settings> all_settings() { return {neuro::Settings{}, scan_settings()}; }

// four slices through the middle of the phantom: every tissue, but quick to make
neuro::Settings slab_settings() {
    neuro::Settings s;
    s.depth = 4;
    return s;
}

// one row of voxels
neuro::Slice row_of(const std::vector<std::uint16_t>& values) {
    neuro::Slice slice(values.size(), 1);
    for (std::size_t x = 0; x < values.size(); ++x) {
        slice(x, 0) = img::Gray16{values[x]};
    }
    return slice;
}

// an image holding each of the 65,536 possible voxel values once
neuro::Slice every_value() {
    neuro::Slice slice(256, 256);
    for (std::size_t v = 0; v < slice.size(); ++v) {
        slice.pixels()[v] = img::Gray16{static_cast<std::uint16_t>(v)};
    }
    return slice;
}

// --- the synthetic head ---

// A fixed checksum, not just two equal runs: it also fails if a compiler, standard
// library, or platform makes different voxels from the same seed.
TEST(NeuroPhantomTest, HasTheSameVoxelsOnEveryPlatform) {
    EXPECT_EQ(neuro::checksum(neuro::make_phantom(slab_settings())), 0xd844933892faf442ULL);
}

TEST(NeuroPhantomTest, HasAirAroundTheHeadAndWhiteMatterInTheMiddle) {
    const neuro::Settings s = slab_settings();
    const std::vector<neuro::Slice> slices = neuro::make_phantom(s);

    ASSERT_EQ(slices.size(), s.depth);
    const neuro::Slice& middle = slices[s.depth / 2];
    EXPECT_LT(middle(0, 0).v(), 200);
    EXPECT_NEAR(middle(s.width / 2, s.height / 2).v(), 2200, 200);
}

TEST(NeuroChecksumTest, ChangesWithValueAndWithOrder) {
    const std::uint64_t original = neuro::checksum({row_of({1, 2, 3})});

    EXPECT_EQ(neuro::checksum({row_of({1, 2, 3})}), original);
    EXPECT_NE(neuro::checksum({row_of({1, 2, 4})}), original);
    EXPECT_NE(neuro::checksum({row_of({1, 3, 2})}), original);
    EXPECT_NE(neuro::checksum({row_of({1, 2, 3 + 256})}), original); // only the high byte
}

// --- the display pipeline ---

TEST(NeuroDisplayTest, ReferenceMatchesHandComputedValues) {
    const neuro::Settings s = scan_settings();

    EXPECT_EQ(neuro::display_exact(0, true, s), 0);
    EXPECT_EQ(neuro::display_exact(1, true, s), 6);     // 255 * (1/522)^0.6 = 5.97
    EXPECT_EQ(neuro::display_exact(261, true, s), 168); // 255 * 0.5^0.6 = 168.2
    EXPECT_EQ(neuro::display_exact(522, true, s), 255); // top of the window
    EXPECT_EQ(neuro::display_exact(65535, true, s), 255);

    EXPECT_EQ(neuro::display_exact(1, false, s), 0);    // 255 * 1/522 = 0.49
    EXPECT_EQ(neuro::display_exact(174, false, s), 85); // a third of the window
    EXPECT_EQ(neuro::display_exact(522, false, s), 255);
}

TEST(NeuroDisplayTest, PipelineMatchesReferenceForEveryInput) {
    const neuro::Slice input = every_value();
    for (const neuro::Settings& s : all_settings()) {
        const img::Brightness shift{static_cast<float>(s.shift / 65535.0)};
        const neuro::Display gamma = input | (shift | neuro::WindowGamma{s.lo, s.hi, s.gamma});
        const neuro::Display linear = input | (shift | neuro::WindowLinear{s.lo, s.hi});

        for (std::size_t v = 0; v < input.size(); ++v) {
            const auto raw = static_cast<std::uint16_t>(v);
            ASSERT_EQ(gamma.pixels()[v].v(), neuro::display_exact(raw, true, s)) << "raw " << v;
            ASSERT_EQ(linear.pixels()[v].v(), neuro::display_exact(raw, false, s)) << "raw " << v;
        }
    }
}

TEST(NeuroDisplayTest, TableMatchesPipelineForEveryInput) {
    const neuro::Slice input = every_value();
    for (const neuro::Settings& s : all_settings()) {
        const auto display = img::Brightness{static_cast<float>(s.shift / 65535.0)} |
                             neuro::WindowGamma{s.lo, s.hi, s.gamma};
        const std::vector<img::Gray> table = neuro::tabulate(display);

        EXPECT_EQ(input | neuro::Lookup{table.data()}, input | display);
    }
}

// Why the 8-bit shortcut isn't exact: rounding to 8 bits before gamma loses detail
// that gamma then stretches. It only shows in the dark background.
TEST(NeuroDisplayTest, RoundingBeforeGammaIsOffByUpToSixOnlyBelowTheHead) {
    const neuro::Settings s = scan_settings();

    std::vector<std::uint8_t> exact(65536);
    neuro::Display rounded_first(256, 256);
    for (std::size_t v = 0; v < exact.size(); ++v) {
        const auto raw = static_cast<std::uint16_t>(v);
        exact[v] = neuro::display_exact(raw, true, s);
        const std::uint8_t eight_bit = neuro::display_exact(raw, false, s);
        rounded_first.pixels()[v] = img::Gray{
            img::saturate_cast<std::uint8_t>(255.0 * std::pow(eight_bit / 255.0, s.gamma))};
    }

    const neuro::Error e =
        neuro::compare({every_value()}, exact, s.head_min,
                       [&](std::size_t, std::size_t i) { return rounded_first.pixels()[i].v(); });
    EXPECT_EQ(e.max_abs, 6);
    EXPECT_GT(e.over_one, 0U);
    EXPECT_EQ(e.head_over_one, 0U);
}

TEST(NeuroCompareTest, CountsErrorsInAndOutsideTheHead) {
    const std::vector<neuro::Slice> input{row_of({0, 10, 100, 200})};
    const std::vector<std::uint8_t> exact(65536, 50);
    const std::vector<int> output{50, 53, 51, 45}; // off by 0, 3, 1, 5

    const neuro::Error e =
        neuro::compare(input, exact, 100, [&](std::size_t, std::size_t i) { return output[i]; });

    EXPECT_EQ(e.max_abs, 5);
    EXPECT_EQ(e.total, 4U);
    EXPECT_EQ(e.over_one, 2U); // an error of 1 is only rounding
    EXPECT_EQ(e.head, 2U);
    EXPECT_EQ(e.head_over_one, 1U);
}

// --- reading a converted scan ---

class NeuroLoadRawTest : public testing::Test {
protected:
    void SetUp() override {
        const auto* info = testing::UnitTest::GetInstance()->current_test_info();
        dir_ = std::filesystem::path(testing::TempDir()) / (std::string("neuro_") + info->name());
        std::filesystem::create_directories(dir_);
    }
    void TearDown() override { std::filesystem::remove_all(dir_); }

    // BASE.txt says 2x1x2 voxels; BASE.u16 holds the bytes given
    std::string write_scan(const std::string& bytes) {
        const std::string base = (dir_ / "scan").string();
        std::ofstream(base + ".txt") << "2 1 2 5 5 527 44\n";
        std::ofstream(base + ".u16", std::ios::binary) << bytes;
        return base;
    }

private:
    std::filesystem::path dir_;
};

TEST_F(NeuroLoadRawTest, ReadsSettingsAndLittleEndianVoxels) {
    const std::string base = write_scan(std::string("\x01\x00\x02\x00\x00\x01\xff\xff", 8));

    neuro::Settings s;
    const std::vector<neuro::Slice> slices = neuro::load_raw(base, s);

    EXPECT_EQ(s.source, "scan");
    EXPECT_EQ(s.shift, 5);
    EXPECT_EQ(s.hi, 527.0);
    EXPECT_EQ(s.head_min, 44);
    ASSERT_EQ(slices.size(), 2U);
    EXPECT_EQ(slices[0], row_of({1, 2}));
    EXPECT_EQ(slices[1], row_of({256, 65535}));
}

TEST_F(NeuroLoadRawTest, ThrowsOnMissingOrTruncatedFiles) {
    neuro::Settings s;
    EXPECT_THROW(static_cast<void>(neuro::load_raw("no/such/scan", s)), std::runtime_error);

    const std::string truncated = write_scan(std::string("\x01\x00\x02\x00\x00", 5));
    EXPECT_THROW(static_cast<void>(neuro::load_raw(truncated, s)), std::runtime_error);
}

} // namespace
