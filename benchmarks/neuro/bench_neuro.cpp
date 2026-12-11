// Times a 16-bit MRI display pipeline in this library and in OpenCV:
//   intensity shift -> window/level -> gamma -> 8-bit
// on a real T1w scan (raw axial slices written by a NIfTI conversion script) or,
// by default, on a synthetic head phantom the size of the MNI152 1 mm grid.
//
// Build (needs OpenCV; only the core module is used):
//   cmake -S . -B build-bench -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
//       -DIMAGE_MANIP_BUILD_BENCHMARKS=ON
//   cmake --build build-bench --target bench_neuro
// Run:
//   ./build-bench/bench_neuro [default] [--data BASE] [--png DIR] [--allow-debug]
//     default      OpenCV on its default thread count (otherwise 1; this library is
//                  single-threaded)
//     --data BASE  read BASE.u16 (little-endian uint16, Z slices of Y rows of X voxels)
//                  and BASE.txt ("W H D SHIFT LO HI HEADMIN") instead of the phantom
//     --png DIR    save the middle axial slice: exact, 8-bit first, and their difference
//     --allow-debug  run even if built without NDEBUG (timings are then meaningless)

#include "img/filters/brightness.h"
#include "img/filters/transform.h"
#include "img/image.h"
#include "img/io.h"
#include "img/numeric.h"
#include "img/pipeline.h"
#include "img/pixel.h"

#include <opencv2/core.hpp>

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

struct Settings {
    std::string source = "synthetic phantom";
    std::size_t width = 182;
    std::size_t height = 218;
    std::size_t depth = 182;
    int shift = 655;   // intensity shift, in raw units
    double lo = 650.0; // window, in units after the shift
    double hi = 3350.0;
    double gamma = 0.6;           // < 1 lifts dark tissue
    std::uint16_t head_min = 100; // raw voxels at or above this count as head
};

constexpr int kReps = 30;

using Slice = img::Image<img::Gray16>;
using Display = img::Image<img::Gray>;

double sq(double v) { return v * v; }

// T1-like head: air, scalp, skull, CSF, folded gray matter, white matter, plus noise
std::vector<Slice> make_phantom(const Settings& s) {
    std::mt19937 rng(42);
    std::normal_distribution<double> noise(0.0, 40.0);
    const double cx = static_cast<double>(s.width) / 2.0;
    const double cy = static_cast<double>(s.height) / 2.0;
    const double cz = static_cast<double>(s.depth) / 2.0;

    std::vector<Slice> slices;
    slices.reserve(s.depth);
    for (std::size_t z = 0; z < s.depth; ++z) {
        Slice slice(s.width, s.height);
        for (std::size_t y = 0; y < s.height; ++y) {
            for (std::size_t x = 0; x < s.width; ++x) {
                const double xd = static_cast<double>(x);
                const double yd = static_cast<double>(y);
                const double zd = static_cast<double>(z);
                // < 1 inside the head
                const double r =
                    std::sqrt(sq((xd - cx) / 80.0) + sq((yd - cy) / 100.0) + sq((zd - cz) / 85.0));
                double v = 0.0;
                if (r > 1.0) {
                    v = std::abs(noise(rng)) * 0.5; // air
                } else {
                    if (r > 0.93) {
                        v = 2600.0; // scalp and fat, bright on T1
                    } else if (r > 0.88) {
                        v = 200.0; // skull, dark on T1
                    } else if (r > 0.83) {
                        v = 600.0; // CSF
                    } else if (r > 0.65) {
                        v = 1500.0 + 250.0 * std::sin(0.35 * xd) * std::cos(0.3 * yd + 0.2 * zd);
                    } else {
                        v = 2200.0; // white matter
                    }
                    v += noise(rng);
                }
                slice(x, y) = img::Gray16{img::saturate_cast<std::uint16_t>(v)};
            }
        }
        slices.push_back(std::move(slice));
    }
    return slices;
}

std::vector<Slice> load_raw(const std::string& base, Settings& s) {
    static_assert(std::endian::native == std::endian::little, "raw slices are little-endian");

    std::ifstream meta(base + ".txt");
    if (!(meta >> s.width >> s.height >> s.depth >> s.shift >> s.lo >> s.hi >> s.head_min)) {
        throw std::runtime_error("cannot read " + base + ".txt");
    }

    std::ifstream data(base + ".u16", std::ios::binary);
    const auto bytes = static_cast<std::streamsize>(s.width * s.height * sizeof(img::Gray16));
    std::vector<Slice> slices;
    slices.reserve(s.depth);
    for (std::size_t z = 0; z < s.depth; ++z) {
        Slice slice(s.width, s.height);
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
        if (!data.read(reinterpret_cast<char*>(slice.data()), bytes)) {
            throw std::runtime_error("cannot read slice " + std::to_string(z) + " of " + base +
                                     ".u16");
        }
        slices.push_back(std::move(slice));
    }
    s.source = std::filesystem::path(base).filename().string();
    return slices;
}

// reference result in double precision, which every variant is checked against
std::uint8_t display_exact(std::uint16_t v, bool with_gamma, const Settings& s) {
    const double shifted = std::min(static_cast<double>(v) + s.shift, 65535.0);
    const double t = std::clamp((shifted - s.lo) / (s.hi - s.lo), 0.0, 1.0);
    return img::saturate_cast<std::uint8_t>(255.0 * (with_gamma ? std::pow(t, s.gamma) : t));
}

// window/level then gamma, 16-bit in, 8-bit out
struct WindowGamma {
    double lo;
    double hi;
    double gamma;

    [[nodiscard]] img::Gray operator()(const img::Gray16& p) const {
        const double t = std::clamp((static_cast<double>(p.v()) - lo) / (hi - lo), 0.0, 1.0);
        return img::Gray{img::saturate_cast<std::uint8_t>(255.0 * std::pow(t, gamma))};
    }
};

// window/level only, 16-bit in, 8-bit out
struct WindowLinear {
    double lo;
    double hi;

    [[nodiscard]] img::Gray operator()(const img::Gray16& p) const {
        const double t = std::clamp((static_cast<double>(p.v()) - lo) / (hi - lo), 0.0, 1.0);
        return img::Gray{img::saturate_cast<std::uint8_t>(255.0 * t)};
    }
};

// A Gray16 -> Gray point op has only 65,536 possible inputs, so it can be
// evaluated once per input and then applied as one table lookup per voxel.
template <typename Op> std::vector<img::Gray> tabulate(const Op& op) {
    std::vector<img::Gray> table(65536);
    for (std::size_t v = 0; v < table.size(); ++v) {
        table[v] = op(img::Gray16{static_cast<std::uint16_t>(v)});
    }
    return table;
}

struct Lookup {
    const img::Gray* table;

    [[nodiscard]] img::Gray operator()(const img::Gray16& p) const noexcept { return table[p.v()]; }
};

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

struct Error {
    int max_abs = 0;
    std::size_t over_one = 0;
    std::size_t total = 0;
    std::size_t head_over_one = 0;
    std::size_t head = 0;
};

// get(z, i) is voxel i of output slice z
template <typename Get>
Error compare(const std::vector<Slice>& in, const std::vector<std::uint8_t>& exact,
              std::uint16_t head_min, Get get) {
    Error e;
    for (std::size_t z = 0; z < in.size(); ++z) {
        const img::Gray16* src = in[z].data();
        for (std::size_t i = 0; i < in[z].size(); ++i) {
            const std::uint16_t v = src[i].v();
            const int d = std::abs(static_cast<int>(get(z, i)) - static_cast<int>(exact[v]));
            const bool in_head = v >= head_min;
            e.max_abs = std::max(e.max_abs, d);
            e.total += 1;
            e.head += in_head ? 1U : 0U;
            if (d > 1) {
                e.over_one += 1;
                e.head_over_one += in_head ? 1U : 0U;
            }
        }
    }
    return e;
}

cv::Mat wrap(const Slice& s) {
    // same buffer, no copy: Image<Gray16> is contiguous row-major 16-bit
    return {static_cast<int>(s.height()), static_cast<int>(s.width()), CV_16UC1,
            const_cast<img::Gray16*>(s.data())}; // NOLINT(cppcoreguidelines-pro-type-const-cast)
}

Display to_display(const cv::Mat& m) {
    Display d(static_cast<std::size_t>(m.cols), static_cast<std::size_t>(m.rows));
    std::memcpy(d.data(), m.ptr<std::uint8_t>(), d.size());
    return d;
}

// saves the slice three ways, anterior at the top, plus all three side by side
void save_slices(const std::filesystem::path& dir, const Display& exact, const Display& quantized) {
    std::filesystem::create_directories(dir);

    Display diff(exact.width(), exact.height());
    for (std::size_t i = 0; i < diff.size(); ++i) {
        const int d = std::abs(static_cast<int>(exact.data()[i].v()) -
                               static_cast<int>(quantized.data()[i].v()));
        diff.data()[i] = img::Gray{img::saturate_cast<std::uint8_t>(40 * d)};
    }

    // rows run posterior to anterior; screens show anterior at the top
    const img::Flip anterior_up{img::Axis::vertical};
    const Display panels[] = {exact | anterior_up, quantized | anterior_up, diff | anterior_up};
    img::save(panels[0], dir / "slice_exact.png");
    img::save(panels[1], dir / "slice_8bit_first.png");
    img::save(panels[2], dir / "slice_diff_x40.png");

    constexpr std::size_t gap = 4;
    const std::size_t w = exact.width();
    Display row(3 * w + 2 * gap, exact.height(), img::Gray{255});
    for (std::size_t p = 0; p < 3; ++p) {
        for (std::size_t y = 0; y < exact.height(); ++y) {
            std::ranges::copy(panels[p].row(y),
                              row.row(y).begin() + static_cast<std::ptrdiff_t>(p * (w + gap)));
        }
    }
    img::save(row, dir / "slice_side_by_side.png");
}

void print_header(std::string_view title) {
    std::printf("\n%s\n", std::string(title).c_str());
    std::printf("  %-44s %9s %9s %7s %8s %6s %7s %8s\n", "variant", "median", "min", "Mvox/s",
                "speedup", "maxerr", "off>1", "in head");
}

double percent(std::size_t part, std::size_t whole) {
    return whole == 0 ? 0.0 : 100.0 * static_cast<double>(part) / static_cast<double>(whole);
}

void print_row(std::string_view name, Timing t, double baseline_ms, Error e) {
    std::printf("  %-44s %7.2fms %7.2fms %7.0f %7.2fx %6d %6.1f%% %7.1f%%\n",
                std::string(name).c_str(), t.median_ms, t.min_ms,
                static_cast<double>(e.total) / t.median_ms / 1000.0, baseline_ms / t.median_ms,
                e.max_abs, percent(e.over_one, e.total), percent(e.head_over_one, e.head));
}

} // namespace

int main(int argc, char** argv) {
    bool default_threads = false;
    [[maybe_unused]] bool allow_debug = false;
    std::string data_base;
    std::filesystem::path png_dir;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "default") {
            default_threads = true;
        } else if (arg == "--data" && i + 1 < argc) {
            data_base = argv[++i];
        } else if (arg == "--png" && i + 1 < argc) {
            png_dir = argv[++i];
        } else if (arg == "--allow-debug") {
            allow_debug = true;
        } else {
            std::fprintf(stderr, "usage: %s [default] [--data BASE] [--png DIR] [--allow-debug]\n",
                         argv[0]);
            return 2;
        }
    }
#ifndef NDEBUG
    if (!allow_debug) {
        std::fprintf(stderr, "bench_neuro was built without NDEBUG, so its timings would be "
                             "meaningless. Build in Release, or pass --allow-debug.\n");
        return 2;
    }
#endif
    if (!default_threads) {
        cv::setNumThreads(1);
    }

    Settings s;
    const std::vector<Slice> slices = data_base.empty() ? make_phantom(s) : load_raw(data_base, s);
    const std::size_t slice_voxels = s.width * s.height;

    Slice volume(s.width, s.height * s.depth); // all slices stacked as one tall image
    for (std::size_t z = 0; z < s.depth; ++z) {
        std::ranges::copy(slices[z].pixels(),
                          volume.pixels().begin() + static_cast<std::ptrdiff_t>(z * slice_voxels));
    }

    std::vector<std::uint8_t> exact_gamma(65536);
    std::vector<std::uint8_t> exact_linear(65536);
    for (std::size_t v = 0; v < 65536; ++v) {
        exact_gamma[v] = display_exact(static_cast<std::uint16_t>(v), true, s);
        exact_linear[v] = display_exact(static_cast<std::uint16_t>(v), false, s);
    }

    // with Apple's GCD backend cv::getNumThreads() always reports the CPU count,
    // but cv::setNumThreads(1) does make parallel_for_ run serially
    std::printf("data: %s, %zux%zux%zu = %.1fM voxels; shift %d, window [%g, %g], gamma %g\n",
                s.source.c_str(), s.width, s.height, s.depth,
                static_cast<double>(slice_voxels * s.depth) / 1e6, s.shift, s.lo, s.hi, s.gamma);
    std::printf("OpenCV %s, threads: %s; %d timed runs each, median and min shown\n",
                cv::getVersionString().c_str(), default_threads ? "default" : "1", kReps);
    std::printf("each run processes the whole volume and includes building any lookup table\n");
    std::printf("errors vs a double-precision reference; \"in head\" = raw voxels >= %d\n",
                static_cast<int>(s.head_min));

    const auto display =
        img::Brightness{static_cast<float>(s.shift / 65535.0)} | WindowGamma{s.lo, s.hi, s.gamma};
    const auto display_linear =
        img::Brightness{static_cast<float>(s.shift / 65535.0)} | WindowLinear{s.lo, s.hi};

    const double alpha = 1.0 / (s.hi - s.lo);
    const double beta = (s.shift - s.lo) / (s.hi - s.lo);

    // ---- shift -> window -> gamma -> 8-bit, slice by slice ----

    std::vector<cv::Mat> cv_accurate_out(s.depth);
    cv::Mat f;
    const Timing cv_accurate = time_ms([&] {
        for (std::size_t z = 0; z < s.depth; ++z) {
            const cv::Mat src = wrap(slices[z]);
            src.convertTo(f, CV_32F, alpha, beta); // shift + window, still unclamped
            cv::max(f, 0.0, f);                    // cv::pow uses |x| for fractional powers
            cv::pow(f, s.gamma, f);
            f.convertTo(cv_accurate_out[z], CV_8U, 255.0); // saturates values above 1
        }
    });

    std::vector<cv::Mat> cv_quantized_out(s.depth);
    cv::Mat u8;
    const Timing cv_quantized = time_ms([&] {
        cv::Mat lut8(1, 256, CV_8U);
        for (int i = 0; i < 256; ++i) {
            lut8.at<std::uint8_t>(i) =
                img::saturate_cast<std::uint8_t>(255.0 * std::pow(i / 255.0, s.gamma));
        }
        for (std::size_t z = 0; z < s.depth; ++z) {
            const cv::Mat src = wrap(slices[z]);
            src.convertTo(u8, CV_8U, 255.0 * alpha, 255.0 * beta); // 8-bit before gamma
            cv::LUT(u8, lut8, cv_quantized_out[z]);
        }
    });

    std::vector<Display> ours_direct_out(s.depth);
    const Timing ours_direct = time_ms([&] {
        for (std::size_t z = 0; z < s.depth; ++z) {
            ours_direct_out[z] = slices[z] | display;
        }
    });

    std::vector<Display> ours_lut_out(s.depth);
    const Timing ours_lut = time_ms([&] {
        const std::vector<img::Gray> table = tabulate(display);
        for (std::size_t z = 0; z < s.depth; ++z) {
            ours_lut_out[z] = slices[z] | Lookup{table.data()};
        }
    });

    std::vector<std::vector<std::uint8_t>> raw_zeroed_out(s.depth);
    const Timing raw_zeroed = time_ms([&] {
        const std::vector<img::Gray> table = tabulate(display);
        const img::Gray* t = table.data();
        for (std::size_t z = 0; z < s.depth; ++z) {
            std::vector<std::uint8_t> o(slice_voxels); // zero-filled, like Image<Gray>
            const img::Gray16* in = slices[z].data();
            for (std::size_t i = 0; i < slice_voxels; ++i) {
                o[i] = t[in[i].v()].v();
            }
            raw_zeroed_out[z] = std::move(o);
        }
    });

    std::vector<std::unique_ptr<std::uint8_t[]>> raw_uninit_out(s.depth);
    const Timing raw_uninit = time_ms([&] {
        const std::vector<img::Gray> table = tabulate(display);
        const img::Gray* t = table.data();
        for (std::size_t z = 0; z < s.depth; ++z) {
            std::unique_ptr<std::uint8_t[]> o(new std::uint8_t[slice_voxels]); // not initialized
            const img::Gray16* in = slices[z].data();
            for (std::size_t i = 0; i < slice_voxels; ++i) {
                o[i] = t[in[i].v()].v();
            }
            raw_uninit_out[z] = std::move(o);
        }
    });

    const Timing table_only = time_ms([&] {
        const std::vector<img::Gray> table = tabulate(display);
        if (table[1234].v() == 7) { // keeps the table from being optimized away
            std::puts("");
        }
    });

    const auto mat_voxel = [](const std::vector<cv::Mat>& out) {
        return [&out](std::size_t z, std::size_t i) { return out[z].ptr<std::uint8_t>()[i]; };
    };
    const auto image_voxel = [](const std::vector<Display>& out) {
        return [&out](std::size_t z, std::size_t i) { return out[z].data()[i].v(); };
    };

    print_header("shift -> window -> gamma -> 8-bit, slice by slice");
    const double base = cv_accurate.median_ms;
    print_row("OpenCV: 4 calls, float intermediates", cv_accurate, base,
              compare(slices, exact_gamma, s.head_min, mat_voxel(cv_accurate_out)));
    print_row("OpenCV: 8-bit first, then cv::LUT (lossy)", cv_quantized, base,
              compare(slices, exact_gamma, s.head_min, mat_voxel(cv_quantized_out)));
    print_row("ours: s | (Brightness | WindowGamma)", ours_direct, base,
              compare(slices, exact_gamma, s.head_min, image_voxel(ours_direct_out)));
    print_row("ours: same op as a 16-bit table, s | Lookup", ours_lut, base,
              compare(slices, exact_gamma, s.head_min, image_voxel(ours_lut_out)));
    print_row("hand-written loop + table, zero-filled out", raw_zeroed, base,
              compare(slices, exact_gamma, s.head_min,
                      [&](std::size_t z, std::size_t i) { return raw_zeroed_out[z][i]; }));
    print_row("hand-written loop + table, uninitialized out", raw_uninit, base,
              compare(slices, exact_gamma, s.head_min,
                      [&](std::size_t z, std::size_t i) { return raw_uninit_out[z][i]; }));
    std::printf("  (building the 65,536-entry table alone: %.2f ms median)\n",
                table_only.median_ms);

    if (!png_dir.empty()) {
        const std::size_t z = s.depth / 2;
        save_slices(png_dir, ours_lut_out[z], to_display(cv_quantized_out[z]));
        std::printf("  saved axial slice %zu of %zu to %s\n", z, s.depth, png_dir.c_str());
    }

    // ---- same pipeline, whole volume as one image ----

    cv::Mat cv_volume_out;
    const Timing cv_volume = time_ms([&] {
        const cv::Mat src = wrap(volume);
        src.convertTo(f, CV_32F, alpha, beta);
        cv::max(f, 0.0, f);
        cv::pow(f, s.gamma, f);
        f.convertTo(cv_volume_out, CV_8U, 255.0);
    });

    Display ours_volume_out;
    const Timing ours_volume = time_ms([&] {
        const std::vector<img::Gray> table = tabulate(display);
        ours_volume_out = volume | Lookup{table.data()};
    });

    print_header("same pipeline, whole volume as one image");
    const double vbase = cv_volume.median_ms;
    print_row("OpenCV: 4 calls, float intermediates", cv_volume, vbase,
              compare(slices, exact_gamma, s.head_min, [&](std::size_t z, std::size_t i) {
                  return cv_volume_out.ptr<std::uint8_t>()[z * slice_voxels + i];
              }));
    print_row("ours: volume | Lookup", ours_volume, vbase,
              compare(slices, exact_gamma, s.head_min, [&](std::size_t z, std::size_t i) {
                  return ours_volume_out.data()[z * slice_voxels + i].v();
              }));

    // where OpenCV's time goes: each of its 4 calls on the whole volume
    {
        const cv::Mat src = wrap(volume);
        cv::Mat f32;
        cv::Mat clamped;
        cv::Mat powed;
        cv::Mat out8;
        src.convertTo(f32, CV_32F, alpha, beta);
        cv::max(f32, 0.0, clamped);
        cv::pow(clamped, s.gamma, powed);
        const Timing t_convert = time_ms([&] { src.convertTo(f32, CV_32F, alpha, beta); });
        const Timing t_max = time_ms([&] { cv::max(f32, 0.0, clamped); });
        const Timing t_pow = time_ms([&] { cv::pow(clamped, s.gamma, powed); });
        const Timing t_back = time_ms([&] { powed.convertTo(out8, CV_8U, 255.0); });
        std::printf("  OpenCV per call (median): convertTo f32 %.2f ms, max %.2f ms, pow %.2f ms, "
                    "convertTo u8 %.2f ms\n",
                    t_convert.median_ms, t_max.median_ms, t_pow.median_ms, t_back.median_ms);
    }

    // ---- control: shift -> window -> 8-bit, no gamma ----

    std::vector<cv::Mat> cv_linear_out(s.depth);
    const Timing cv_linear = time_ms([&] {
        for (std::size_t z = 0; z < s.depth; ++z) {
            wrap(slices[z]).convertTo(cv_linear_out[z], CV_8U, 255.0 * alpha, 255.0 * beta);
        }
    });

    std::vector<Display> ours_linear_out(s.depth);
    const Timing ours_linear = time_ms([&] {
        for (std::size_t z = 0; z < s.depth; ++z) {
            ours_linear_out[z] = slices[z] | display_linear;
        }
    });

    std::vector<Display> ours_linear_lut_out(s.depth);
    const Timing ours_linear_lut = time_ms([&] {
        const std::vector<img::Gray> table = tabulate(display_linear);
        for (std::size_t z = 0; z < s.depth; ++z) {
            ours_linear_lut_out[z] = slices[z] | Lookup{table.data()};
        }
    });

    print_header("control: shift -> window -> 8-bit, no gamma (OpenCV needs one convertTo)");
    const double lbase = cv_linear.median_ms;
    print_row("OpenCV: 1 call", cv_linear, lbase,
              compare(slices, exact_linear, s.head_min, mat_voxel(cv_linear_out)));
    print_row("ours: s | (Brightness | WindowLinear)", ours_linear, lbase,
              compare(slices, exact_linear, s.head_min, image_voxel(ours_linear_out)));
    print_row("ours: same op as a 16-bit table, s | Lookup", ours_linear_lut, lbase,
              compare(slices, exact_linear, s.head_min, image_voxel(ours_linear_lut_out)));

    return 0;
}
