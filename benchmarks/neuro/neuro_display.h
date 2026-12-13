#pragma once

// The parts of the neuroimaging benchmark that don't need OpenCV: its input data,
// the display pipeline, and the check against the reference. They are separate
// from bench_neuro.cpp so that tests/test_neuro_display.cpp can test them.

#include "img/image.h"
#include "img/numeric.h"
#include "img/pixel.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <ios>
#include <random>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace neuro {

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

using Slice = img::Image<img::Gray16>;
using Display = img::Image<img::Gray>;

inline std::int64_t sq(std::int64_t v) { return v * v; }

// Random noise with mean 0 and standard deviation 1. std::normal_distribution
// gives different numbers on different standard libraries, but std::mt19937's own
// output is fixed by the C++ standard, so this adds up 12 of its draws instead.
inline double noise(std::mt19937& rng) {
    std::int64_t sum = 0;
    for (int i = 0; i < 12; ++i) {
        sum += static_cast<std::int64_t>(rng() >> 16U); // 0 to 65535
    }
    return static_cast<double>(sum - 6 * 65535) / 65536.0;
}

// T1-like head: air, scalp, skull, CSF, folded gray matter, white matter, plus noise
inline std::vector<Slice> make_phantom(const Settings& s) {
    std::mt19937 rng(42);
    const auto cx = static_cast<std::int64_t>(s.width / 2);
    const auto cy = static_cast<std::int64_t>(s.height / 2);
    const auto cz = static_cast<std::int64_t>(s.depth / 2);

    std::vector<Slice> slices;
    slices.reserve(s.depth);
    for (std::size_t z = 0; z < s.depth; ++z) {
        Slice slice(s.width, s.height);
        for (std::size_t y = 0; y < s.height; ++y) {
            for (std::size_t x = 0; x < s.width; ++x) {
                const double xd = static_cast<double>(x);
                const double yd = static_cast<double>(y);
                const double zd = static_cast<double>(z);
                // < 1 inside the head: the length of (dx/80, dy/100, dz/85), summed in
                // whole numbers so a voxel on a boundary lands on the same side everywhere
                const std::int64_t sum = sq((static_cast<std::int64_t>(x) - cx) * 8500) +
                                         sq((static_cast<std::int64_t>(y) - cy) * 6800) +
                                         sq((static_cast<std::int64_t>(z) - cz) * 8000);
                const double r = std::sqrt(static_cast<double>(sum)) / 680000.0;
                double v = 0.0;
                if (r > 1.0) {
                    v = std::abs(40.0 * noise(rng)) * 0.5; // air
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
                    v += 40.0 * noise(rng);
                }
                slice(x, y) = img::Gray16{img::saturate_cast<std::uint16_t>(v)};
            }
        }
        slices.push_back(std::move(slice));
    }
    return slices;
}

inline std::vector<Slice> load_raw(const std::string& base, Settings& s) {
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

// FNV-1a over the voxels, so a printed result can be tied to its exact input
inline std::uint64_t checksum(const std::vector<Slice>& slices) {
    std::uint64_t h = 14695981039346656037ULL;
    for (const Slice& slice : slices) {
        for (const img::Gray16& p : slice.pixels()) {
            h = (h ^ (p.v() & 0xFFU)) * 1099511628211ULL;
            h = (h ^ (static_cast<unsigned>(p.v()) >> 8U)) * 1099511628211ULL;
        }
    }
    return h;
}

// reference result in double precision, which every variant is checked against
inline std::uint8_t display_exact(std::uint16_t v, bool with_gamma, const Settings& s) {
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

} // namespace neuro
