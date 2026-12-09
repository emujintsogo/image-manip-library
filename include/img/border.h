#pragma once

#include <algorithm>
#include <cassert>
#include <concepts>
#include <cstddef>

namespace img {

// Compile-time border policy for out-of-bounds 1D coordinate remapping.
//
// - Precondition: extent > 0.
// - Postcondition: policy(coord, extent) returns an index in [0, extent - 1].
// - Stateless tag types allow the compiler to inline border handling inside
//   convolution loops without runtime branches.
template <typename B>
concept BorderPolicy =
    std::regular<B> && requires(const B& policy, std::ptrdiff_t coord, std::ptrdiff_t extent) {
        { policy(coord, extent) } -> std::same_as<std::ptrdiff_t>;
    };

struct ClampBorder {
    [[nodiscard]] constexpr std::ptrdiff_t operator()(std::ptrdiff_t coord,
                                                      std::ptrdiff_t extent) const noexcept {
        assert(extent > 0);
        return std::clamp(coord, std::ptrdiff_t{0}, extent - 1);
    }

    constexpr bool operator==(const ClampBorder&) const = default;
};

struct ReflectBorder {
    [[nodiscard]] constexpr std::ptrdiff_t operator()(std::ptrdiff_t coord,
                                                      std::ptrdiff_t extent) const noexcept {
        assert(extent > 0);
        if (extent == 1) {
            return 0;
        }
        const std::ptrdiff_t period = 2 * (extent - 1);
        std::ptrdiff_t r = coord % period;
        if (r < 0) {
            r += period;
        }
        return r < extent ? r : period - r;
    }

    constexpr bool operator==(const ReflectBorder&) const = default;
};

// Wraps out-of-bounds coordinates periodically: b c d | a b c d | a b c.
struct WrapBorder {
    [[nodiscard]] constexpr std::ptrdiff_t operator()(std::ptrdiff_t coord,
                                                      std::ptrdiff_t extent) const noexcept {
        assert(extent > 0);
        std::ptrdiff_t r = coord % extent;
        if (r < 0) {
            r += extent;
        }
        return r;
    }

    constexpr bool operator==(const WrapBorder&) const = default;
};

} // namespace img
