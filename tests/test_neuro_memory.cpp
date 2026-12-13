#include "neuro_display.h"

#include "img/filters/brightness.h"
#include "img/image.h"
#include "img/pipeline.h"
#include "img/pixel.h"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <new>
#include <vector>

#if IMAGE_MANIP_HAS_OPENCV
#include <opencv2/core.hpp>
#endif

#include <gtest/gtest.h>

// Checks how much memory the neuroimaging benchmark's 16-bit lookup table costs,
// and compares it with the OpenCV calls that bench_neuro times. Memory means the
// bytes a route allocates on top of its output image, which every route needs.
// It depends on the size of the scan, not on its content, so no download is needed.

namespace {
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
std::size_t allocated_bytes = 0;
} // namespace

// Replaces every form that a container or GoogleTest uses here, so memory from any
// of them is freed by a matching operator delete. The array forms call these.
// NOLINTBEGIN(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)
void* operator new(std::size_t size, const std::nothrow_t& /*tag*/) noexcept {
    allocated_bytes += size;
    return std::malloc(size == 0 ? 1 : size);
}

void* operator new(std::size_t size) {
    if (void* p = ::operator new(size, std::nothrow)) {
        return p;
    }
    throw std::bad_alloc{};
}

void operator delete(void* p) noexcept { std::free(p); }

void operator delete(void* p, std::size_t /*size*/) noexcept { std::free(p); }

void operator delete(void* p, const std::nothrow_t& /*tag*/) noexcept { std::free(p); }
// NOLINTEND(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)

namespace {

// false when a tool such as Valgrind replaces operator new itself
bool allocations_are_counted() {
    const std::size_t before = allocated_bytes;
    void* volatile probe = ::operator new(1);
    ::operator delete(probe);
    return allocated_bytes != before;
}

template <typename F> std::size_t bytes_allocated_by(const F& run) {
    const std::size_t before = allocated_bytes;
    run();
    return allocated_bytes - before;
}

// one 8-bit result for each of the 65,536 possible 16-bit voxels
constexpr std::size_t table_bytes = 65536;

// the size and display settings of the sub-01 scan
neuro::Settings scan_settings() {
    neuro::Settings s;
    s.width = 160;
    s.height = 192;
    s.depth = 192;
    s.shift = 5;
    s.lo = 5.0;
    s.hi = 527.0;
    return s;
}

// images that go through every 16-bit value in turn
std::vector<neuro::Slice> make_images(std::size_t count, std::size_t width, std::size_t height) {
    std::vector<neuro::Slice> images(count, neuro::Slice(width, height));
    std::uint16_t v = 0;
    for (neuro::Slice& image : images) {
        for (img::Gray16& p : image.pixels()) {
            p = img::Gray16{v++};
        }
    }
    return images;
}

// bench_neuro's two layouts: one image per slice, or all slices in one tall image
std::vector<neuro::Slice> scan_slices(const neuro::Settings& s) {
    return make_images(s.depth, s.width, s.height);
}

std::vector<neuro::Slice> scan_volume(const neuro::Settings& s) {
    return make_images(1, s.width, s.height * s.depth);
}

auto display_op(const neuro::Settings& s) {
    return img::Brightness{static_cast<float>(s.shift / 65535.0)} |
           neuro::WindowGamma{s.lo, s.hi, s.gamma};
}

std::size_t voxels(const std::vector<neuro::Slice>& in) { return in.size() * in.front().size(); }

// what a route allocated on top of its output of one byte per voxel
std::size_t extra_bytes(std::size_t total, const std::vector<neuro::Slice>& in) {
    EXPECT_GE(total, voxels(in)) << "the output itself wasn't counted";
    return total < voxels(in) ? 0 : total - voxels(in);
}

// the largest difference from the reference, so a route that skips work can't pass
template <typename Get>
int max_error(const std::vector<neuro::Slice>& in, const neuro::Settings& s, Get get) {
    std::vector<std::uint8_t> exact(65536);
    for (std::size_t v = 0; v < exact.size(); ++v) {
        exact[v] = neuro::display_exact(static_cast<std::uint16_t>(v), true, s);
    }
    return neuro::compare(in, exact, s.head_min, get).max_abs;
}

std::size_t table_route_extra(const std::vector<neuro::Slice>& in, const neuro::Settings& s) {
    std::vector<neuro::Display> out(in.size());
    const std::size_t total = bytes_allocated_by([&] {
        const std::vector<img::Gray> table = neuro::tabulate(display_op(s));
        for (std::size_t z = 0; z < in.size(); ++z) {
            out[z] = in[z] | neuro::Lookup{table.data()};
        }
    });
    EXPECT_EQ(
        max_error(in, s, [&](std::size_t z, std::size_t i) { return out[z].pixels()[i].v(); }), 0);
    return extra_bytes(total, in);
}

class NeuroMemoryTest : public testing::Test {
protected:
    void SetUp() override {
        if (!allocations_are_counted()) {
            GTEST_SKIP() << "allocations are not counted here (e.g. under Valgrind)";
        }
    }

    neuro::Settings settings = scan_settings();
};

TEST_F(NeuroMemoryTest, TableCostsTheSameForAnyImageSize) {
    EXPECT_EQ(table_route_extra(make_images(1, 1, 1), settings), table_bytes);
    EXPECT_EQ(table_route_extra(make_images(1, 160, 192), settings), table_bytes);
    EXPECT_EQ(table_route_extra(scan_volume(settings), settings), table_bytes);
}

TEST_F(NeuroMemoryTest, AllSlicesShareOneTable) {
    EXPECT_EQ(table_route_extra(scan_slices(settings), settings), table_bytes);
}

TEST_F(NeuroMemoryTest, PipelineWithoutTableOnlyAllocatesItsOutput) {
    const neuro::Slice slice = make_images(1, 160, 192).front();
    const auto op = display_op(settings);
    neuro::Display out;

    EXPECT_EQ(bytes_allocated_by([&] { out = slice | op; }), slice.size());
}

#if IMAGE_MANIP_HAS_OPENCV

// Counts the pixel buffers of every cv::Mat made while it exists. OpenCV's small
// internal allocations are left out, so its memory is never overstated.
class CountingMatAllocator : public cv::MatAllocator {
public:
    CountingMatAllocator() { cv::Mat::setDefaultAllocator(this); }
    ~CountingMatAllocator() override { cv::Mat::setDefaultAllocator(standard); }
    CountingMatAllocator(const CountingMatAllocator&) = delete;
    CountingMatAllocator& operator=(const CountingMatAllocator&) = delete;
    CountingMatAllocator(CountingMatAllocator&&) = delete;
    CountingMatAllocator& operator=(CountingMatAllocator&&) = delete;

    cv::UMatData* allocate(int dims, const int* sizes, int type, void* data, std::size_t* step,
                           cv::AccessFlag flags, cv::UMatUsageFlags usage) const override {
        cv::UMatData* buffer = standard->allocate(dims, sizes, type, data, step, flags, usage);
        bytes_ += buffer->size;
        return buffer;
    }
    bool allocate(cv::UMatData* buffer, cv::AccessFlag flags,
                  cv::UMatUsageFlags usage) const override {
        return standard->allocate(buffer, flags, usage);
    }
    void deallocate(cv::UMatData* buffer) const override { standard->deallocate(buffer); }

    [[nodiscard]] std::size_t bytes() const { return bytes_; }

private:
    cv::MatAllocator* standard = cv::Mat::getStdAllocator();
    mutable std::size_t bytes_ = 0; // OpenCV only calls allocate() on a const allocator
};

cv::Mat wrap(const neuro::Slice& s) {
    return {static_cast<int>(s.height()), static_cast<int>(s.width()), CV_16UC1,
            const_cast<img::Gray16*>(s.data())}; // NOLINT(cppcoreguidelines-pro-type-const-cast)
}

int max_error(const std::vector<neuro::Slice>& in, const neuro::Settings& s,
              const std::vector<cv::Mat>& out) {
    return max_error(in, s, [&out](std::size_t z, std::size_t i) {
        const auto width = static_cast<std::size_t>(out[z].cols);
        return out[z].at<std::uint8_t>(static_cast<int>(i / width), static_cast<int>(i % width));
    });
}

// OpenCV's exact route: the same 4 calls as in bench_neuro
std::size_t opencv_route_extra(const std::vector<neuro::Slice>& in, const neuro::Settings& s) {
    const double alpha = 1.0 / (s.hi - s.lo);
    const double beta = (s.shift - s.lo) / (s.hi - s.lo);
    std::vector<cv::Mat> out(in.size());
    const CountingMatAllocator counter;
    cv::Mat f; // reused for every slice
    for (std::size_t z = 0; z < in.size(); ++z) {
        wrap(in[z]).convertTo(f, CV_32F, alpha, beta);
        cv::max(f, 0.0, f);
        cv::pow(f, s.gamma, f);
        f.convertTo(out[z], CV_8U, 255.0);
    }
    const std::size_t total = counter.bytes();
    EXPECT_LE(max_error(in, s, out), 1);
    return extra_bytes(total, in);
}

TEST_F(NeuroMemoryTest, OpenCVNeedsAFloatPerVoxelForAWholeVolume) {
    const std::vector<neuro::Slice> volume = scan_volume(settings);
    const std::size_t opencv = opencv_route_extra(volume, settings);

    EXPECT_GE(opencv, voxels(volume) * sizeof(float));
    EXPECT_GE(opencv, 360 * table_route_extra(volume, settings));
}

// the gap is much smaller here, because OpenCV can reuse one slice of floats
TEST_F(NeuroMemoryTest, OpenCVNeedsAFloatPerVoxelOfOneSlice) {
    const std::vector<neuro::Slice> slices = scan_slices(settings);
    const std::size_t opencv = opencv_route_extra(slices, settings);

    EXPECT_GE(opencv, slices.front().size() * sizeof(float));
    EXPECT_GT(opencv, table_route_extra(slices, settings));
}

// the saving comes from the table, not from the library that applies it
TEST_F(NeuroMemoryTest, OpenCVNeedsNoMoreThanTheSameTable) {
    const std::vector<neuro::Slice> volume = scan_volume(settings);
    std::vector<img::Gray> table = neuro::tabulate(display_op(settings));
    const cv::Mat lut(1, static_cast<int>(table.size()), CV_8UC1, table.data());
    std::vector<cv::Mat> out(1);

    const CountingMatAllocator counter;
    try {
        cv::LUT(wrap(volume.front()), lut, out.front());
    } catch (const cv::Exception&) {
        GTEST_SKIP() << "cv::LUT only takes 16-bit input since OpenCV 5";
    }
    EXPECT_EQ(counter.bytes(), voxels(volume)); // only its output
    EXPECT_EQ(max_error(volume, settings, out), 0);
}

#endif

} // namespace
