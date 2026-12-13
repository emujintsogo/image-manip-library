// Times a 16-bit MRI display pipeline in this library and in OpenCV:
//   intensity shift -> window/level -> gamma -> 8-bit
// on a real T1w scan (raw axial slices written by a NIfTI conversion script) or,
// by default, on a synthetic head phantom the size of the MNI152 1 mm grid.
//
// Build (needs OpenCV; only the core module is used):
//   cmake -S . -B build-bench -DCMAKE_BUILD_TYPE=Release
//       -DBUILD_TESTING=OFF -DIMAGE_MANIP_BUILD_BENCHMARKS=ON
//   cmake --build build-bench --target bench_neuro
// Run:
//   ./build-bench/bench_neuro [default] [--data BASE] [--png DIR] [--reps N] [--allow-debug]
//     default      OpenCV on its default thread count (otherwise 1; this library is
//                  single-threaded)
//     --data BASE  read BASE.u16 (little-endian uint16, Z slices of Y rows of X voxels)
//                  and BASE.txt ("W H D SHIFT LO HI HEADMIN") instead of the phantom
//     --png DIR    save the middle axial slice: exact, 8-bit first, and their difference
//     --reps N     timed runs per variant (default 30); 1 is enough to only check the output
//     --allow-debug  run even if built without NDEBUG (timings are then meaningless)
// Exits with 1 if a variant that should match the reference exactly doesn't.

#include "neuro_display.h"

#include "img/filters/brightness.h"
#include "img/filters/transform.h"
#include "img/image.h"
#include "img/io.h"
#include "img/numeric.h"
#include "img/pipeline.h"
#include "img/pixel.h"

#include <opencv2/core.hpp>

#include <algorithm>
#include <chrono>
#include <cinttypes>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using neuro::compare;
using neuro::Display;
using neuro::display_exact;
using neuro::Error;
using neuro::load_raw;
using neuro::Lookup;
using neuro::make_phantom;
using neuro::Settings;
using neuro::Slice;
using neuro::tabulate;
using neuro::WindowGamma;
using neuro::WindowLinear;

struct Timing {
    double median_ms;
    double min_ms;
};

template <typename F> Timing time_runs(int reps, F&& run) {
    run(); // warm-up
    std::vector<double> ms;
    ms.reserve(static_cast<std::size_t>(reps));
    for (int i = 0; i < reps; ++i) {
        const auto t0 = std::chrono::steady_clock::now();
        run();
        const auto t1 = std::chrono::steady_clock::now();
        ms.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
    }
    std::ranges::sort(ms);
    return {ms[ms.size() / 2], ms.front()};
}

cv::Mat wrap(const Slice& s) {
    // same buffer, no copy: Image<Gray16> is contiguous row-major 16-bit
    return {static_cast<int>(s.height()), static_cast<int>(s.width()), CV_16UC1,
            const_cast<img::Gray16*>(s.data())}; // NOLINT(cppcoreguidelines-pro-type-const-cast)
}

// the same table, as the Mat that cv::LUT takes
cv::Mat wrap(std::vector<img::Gray>& table) {
    return {1, static_cast<int>(table.size()), CV_8UC1, table.data()};
}

// OpenCV 5's cv::LUT also takes 16-bit input with a 65,536-entry table; older
// versions only take 8-bit input, and throw
bool lut_takes_16_bit() {
    try {
        std::vector<img::Gray> table(65536);
        cv::Mat out;
        cv::LUT(cv::Mat(1, 1, CV_16UC1, cv::Scalar(0)), wrap(table), out);
        return true;
    } catch (const cv::Exception&) {
        return false;
    }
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
    int reps = 30;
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
        } else if (arg == "--reps" && i + 1 < argc) {
            reps = std::atoi(argv[++i]);
        } else if (arg == "--allow-debug") {
            allow_debug = true;
        } else {
            reps = 0;
        }
        if (reps < 1) {
            std::fprintf(stderr,
                         "usage: %s [default] [--data BASE] [--png DIR] [--reps N] "
                         "[--allow-debug]\n",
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

    const auto time_ms = [reps](auto&& run) { return time_runs(reps, run); };

    // prints the row of a variant that has to match the reference on every voxel
    bool all_exact = true;
    const auto print_exact_row = [&all_exact](std::string_view name, Timing t, double baseline_ms,
                                              Error e) {
        print_row(name, t, baseline_ms, e);
        if (e.max_abs != 0) {
            all_exact = false;
            std::fprintf(stderr, "NOT EXACT: %s (off by up to %d)\n", std::string(name).c_str(),
                         e.max_abs);
        }
    };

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
                cv::getVersionString().c_str(), default_threads ? "default" : "1", reps);
    std::printf("each run processes the whole volume and includes building any lookup table\n");
    std::printf("input checksum %016" PRIx64 "; compiler %s\n", neuro::checksum(slices),
                __VERSION__);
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

    const bool has_lut16 = lut_takes_16_bit();
    std::vector<cv::Mat> cv_lut16_out(s.depth);
    Timing cv_lut16{};
    if (has_lut16) {
        cv_lut16 = time_ms([&] {
            std::vector<img::Gray> table = tabulate(display);
            for (std::size_t z = 0; z < s.depth; ++z) {
                cv::LUT(wrap(slices[z]), wrap(table), cv_lut16_out[z]);
            }
        });
    }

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
    if (has_lut16) {
        print_exact_row("OpenCV: same 16-bit table, cv::LUT", cv_lut16, base,
                        compare(slices, exact_gamma, s.head_min, mat_voxel(cv_lut16_out)));
    } else {
        std::printf("  (this OpenCV's cv::LUT has no 16-bit input: variant skipped)\n");
    }
    print_exact_row("ours: s | (Brightness | WindowGamma)", ours_direct, base,
                    compare(slices, exact_gamma, s.head_min, image_voxel(ours_direct_out)));
    print_exact_row("ours: same op as a 16-bit table, s | Lookup", ours_lut, base,
                    compare(slices, exact_gamma, s.head_min, image_voxel(ours_lut_out)));
    print_exact_row("hand-written loop + table, zero-filled out", raw_zeroed, base,
                    compare(slices, exact_gamma, s.head_min,
                            [&](std::size_t z, std::size_t i) { return raw_zeroed_out[z][i]; }));
    print_exact_row("hand-written loop + table, uninitialized out", raw_uninit, base,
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

    cv::Mat cv_volume_lut16_out;
    Timing cv_volume_lut16{};
    if (has_lut16) {
        cv_volume_lut16 = time_ms([&] {
            std::vector<img::Gray> table = tabulate(display);
            cv::LUT(wrap(volume), wrap(table), cv_volume_lut16_out);
        });
    }

    print_header("same pipeline, whole volume as one image");
    const double vbase = cv_volume.median_ms;
    print_row("OpenCV: 4 calls, float intermediates", cv_volume, vbase,
              compare(slices, exact_gamma, s.head_min, [&](std::size_t z, std::size_t i) {
                  return cv_volume_out.ptr<std::uint8_t>()[z * slice_voxels + i];
              }));
    if (has_lut16) {
        print_exact_row("OpenCV: same 16-bit table, cv::LUT", cv_volume_lut16, vbase,
                        compare(slices, exact_gamma, s.head_min, [&](std::size_t z, std::size_t i) {
                            return cv_volume_lut16_out.ptr<std::uint8_t>()[z * slice_voxels + i];
                        }));
    }
    print_exact_row("ours: volume | Lookup", ours_volume, vbase,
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
    print_exact_row("ours: s | (Brightness | WindowLinear)", ours_linear, lbase,
                    compare(slices, exact_linear, s.head_min, image_voxel(ours_linear_out)));
    print_exact_row("ours: same op as a 16-bit table, s | Lookup", ours_linear_lut, lbase,
                    compare(slices, exact_linear, s.head_min, image_voxel(ours_linear_lut_out)));

    return all_exact ? 0 : 1;
}
