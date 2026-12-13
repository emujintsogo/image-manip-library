// Proof of concept: the two fixes on the "Limitations and fixes" slide, timed
// against today's img::Flip and img::Brightness on a 4K RGB image.
//
// - Flip today copies the image, then reverses or swaps rows in place. The fix
//   writes each row straight to its mirrored place.
// - Brightness today does double math on every channel. An 8-bit channel has
//   only 256 values, so the fix works them out once into a table.
//
// Both fixes must give exactly the same image as today's code; the program
// stops if they don't. A plain loop over raw bytes is the floor.
//
// build: the poc_fixes target in CMakeLists.txt, in Release

#include "fast_ops.h"

#include "img/filters/brightness.h"
#include "img/filters/transform.h"
#include "img/image.h"
#include "img/pipeline.h"
#include "img/pixel.h"
#include "img/types.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <random>
#include <vector>

namespace {

constexpr std::size_t kWidth = 3840;
constexpr std::size_t kHeight = 2160;
constexpr int kReps = 30;
constexpr float kAmount = 0.1F;

// ---------- floors: plain loops over raw bytes ----------

std::unique_ptr<std::uint8_t[]> raw_flip_h(const std::uint8_t* src) {
    auto out = std::unique_ptr<std::uint8_t[]>(new std::uint8_t[kWidth * kHeight * 3]);
    for (std::size_t y = 0; y < kHeight; ++y) {
        const std::uint8_t* in_row = src + (y * kWidth * 3);
        std::uint8_t* out_row = out.get() + (y * kWidth * 3);
        for (std::size_t x = 0; x < kWidth; ++x) {
            std::memcpy(out_row + (x * 3), in_row + ((kWidth - 1 - x) * 3), 3);
        }
    }
    return out;
}

std::unique_ptr<std::uint8_t[]> raw_flip_v(const std::uint8_t* src) {
    auto out = std::unique_ptr<std::uint8_t[]>(new std::uint8_t[kWidth * kHeight * 3]);
    for (std::size_t y = 0; y < kHeight; ++y) {
        std::memcpy(out.get() + (y * kWidth * 3), src + ((kHeight - 1 - y) * kWidth * 3),
                    kWidth * 3);
    }
    return out;
}

std::unique_ptr<std::uint8_t[]> raw_brightness(const std::uint8_t* src,
                                               const std::array<std::uint8_t, 256>& table) {
    const std::size_t n = kWidth * kHeight * 3;
    auto out = std::unique_ptr<std::uint8_t[]>(new std::uint8_t[n]);
    for (std::size_t i = 0; i < n; ++i) {
        out[i] = table[src[i]];
    }
    return out;
}

// ---------- timing ----------

struct Timing {
    double median_ms;
    double min_ms;
};

template <typename F> Timing time_ms(F&& run) {
    run(); // warm-up
    std::vector<double> ms;
    ms.reserve(kReps);
    for (int i = 0; i < kReps; ++i) {
        const auto t0 = std::chrono::steady_clock::now();
        run();
        const auto t1 = std::chrono::steady_clock::now();
        ms.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
    }
    std::ranges::sort(ms);
    return {ms[ms.size() / 2], ms.front()};
}

void print_row(const char* name, Timing t, Timing today) {
    std::printf("  %-40s %8.2fms %8.2fms %7.2fx\n", name, t.median_ms, t.min_ms,
                today.median_ms / t.median_ms);
}

void require(bool ok, const char* what) {
    if (!ok) {
        std::fprintf(stderr, "MISMATCH: %s\n", what);
        std::exit(1);
    }
}

bool same_bytes(const img::Image<img::RGB>& image, const std::uint8_t* raw) {
    return std::memcmp(image.data(), raw, kWidth * kHeight * 3) == 0;
}

} // namespace

int main() {
    img::Image<img::RGB> src(kWidth, kHeight);
    std::mt19937 rng(46);
    // straight from the generator: the standard's distributions differ by platform
    const auto byte = [&rng] { return static_cast<std::uint8_t>(rng() & 0xFFU); };
    for (img::RGB& p : src.pixels()) {
        const std::uint8_t r = byte();
        const std::uint8_t g = byte();
        const std::uint8_t b = byte();
        p = img::RGB{r, g, b};
    }
    const auto* raw = reinterpret_cast<const std::uint8_t*>(src.data());
    static_assert(sizeof(img::RGB) == 3);

    // same output first
    const img::Flip flip_h{img::Axis::horizontal};
    const img::Flip flip_v{img::Axis::vertical};
    const img::Brightness brightness{kAmount};
    const poc::BrightnessTable brightness_table{kAmount};

    require(poc::flip_one_pass(src, img::Axis::horizontal) == flip_h(src), "flip horizontal");
    require(poc::flip_one_pass(src, img::Axis::vertical) == flip_v(src), "flip vertical");
    require(poc::flip_vertical_memcpy(src) == flip_v(src), "flip vertical, memcpy");
    require((src | brightness_table) == (src | brightness), "brightness");
    require(same_bytes(flip_h(src), raw_flip_h(raw).get()), "raw flip horizontal");
    require(same_bytes(flip_v(src), raw_flip_v(raw).get()), "raw flip vertical");
    require(same_bytes(src | brightness, raw_brightness(raw, brightness_table.table).get()),
            "raw brightness");

    std::printf("data: %zux%zu RGB (%.1f MB), random pixels; brightness amount %.2f\n", kWidth,
                kHeight, static_cast<double>(kWidth * kHeight * 3) / 1e6,
                static_cast<double>(kAmount));
    std::printf("%d timed runs each, median and min shown; every run allocates its output\n",
                kReps);
    std::printf("all fixes checked: identical output to today's img:: code\n\n");

    img::Image<img::RGB> out;
    std::unique_ptr<std::uint8_t[]> raw_out;

    std::printf("flip horizontal\n");
    std::printf("  %-40s %8s   %8s   %7s\n", "variant", "median", "min", "speedup");
    const Timing h_today = time_ms([&] { out = flip_h(src); });
    const Timing h_fix = time_ms([&] { out = poc::flip_one_pass(src, img::Axis::horizontal); });
    const Timing h_raw = time_ms([&] { raw_out = raw_flip_h(raw); });
    print_row("today: img::Flip (copy, then reverse)", h_today, h_today);
    print_row("fix: one pass (reverse_copy per row)", h_fix, h_today);
    print_row("floor: plain loop over raw bytes", h_raw, h_today);

    std::printf("\nflip vertical\n");
    std::printf("  %-40s %8s   %8s   %7s\n", "variant", "median", "min", "speedup");
    const Timing v_today = time_ms([&] { out = flip_v(src); });
    const Timing v_fix = time_ms([&] { out = poc::flip_one_pass(src, img::Axis::vertical); });
    const Timing v_raw = time_ms([&] { raw_out = raw_flip_v(raw); });
    const Timing v_memcpy = time_ms([&] { out = poc::flip_vertical_memcpy(src); });
    const Timing v_alloc = time_ms([&] { out = img::Image<img::RGB>(kWidth, kHeight); });
    print_row("today: img::Flip (copy, then swap rows)", v_today, v_today);
    print_row("fix: one pass (copy rows in reverse)", v_fix, v_today);
    print_row("fix: one pass, memcpy per row", v_memcpy, v_today);
    print_row("floor: plain loop over raw bytes", v_raw, v_today);
    print_row("(no flip) a new zero-filled 4K Image alone", v_alloc, v_today);

    std::printf("\nbrightness\n");
    std::printf("  %-40s %8s   %8s   %7s\n", "variant", "median", "min", "speedup");
    const Timing b_today = time_ms([&] { out = src | brightness; });
    const Timing b_fix = time_ms([&] { out = src | poc::BrightnessTable{kAmount}; });
    const Timing b_raw = time_ms([&] { raw_out = raw_brightness(raw, brightness_table.table); });
    print_row("today: img::Brightness (double math)", b_today, b_today);
    print_row("fix: 256-entry table, built every run", b_fix, b_today);
    print_row("floor: plain loop over raw bytes", b_raw, b_today);

    return static_cast<int>(out.empty()) + static_cast<int>(raw_out == nullptr);
}
