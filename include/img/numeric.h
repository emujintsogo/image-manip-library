#pragma once

#include <concepts>
#include <limits>
#include <type_traits>
#include <utility>

namespace img {

template <typename T>
concept ChannelValue =
    (std::integral<T> && !std::same_as<std::remove_cv_t<T>, bool>) ||
    std::floating_point<T>;

template <ChannelValue To, ChannelValue From>
[[nodiscard]] constexpr To saturate_cast(From v) noexcept
{
    if constexpr (std::floating_point<From> && std::integral<To>) {
        if (v != v) {
            return To{0};
        }

        constexpr auto lo = static_cast<From>(std::numeric_limits<To>::min());
        constexpr auto hi = static_cast<From>(std::numeric_limits<To>::max());

        if (v <= lo) {
            return std::numeric_limits<To>::min();
        }
        if (v >= hi) {
            return std::numeric_limits<To>::max();
        }

        const From rounded = v >= From{0} ? v + From{0.5} : v - From{0.5};
        if (rounded <= lo) {
            return std::numeric_limits<To>::min();
        }
        if (rounded >= hi) {
            return std::numeric_limits<To>::max();
        }
        return static_cast<To>(rounded);
    }
    else if constexpr (std::integral<From> && std::integral<To>) {
        if (std::cmp_less(v, std::numeric_limits<To>::min())) {
            return std::numeric_limits<To>::min();
        }
        if (std::cmp_greater(v, std::numeric_limits<To>::max())) {
            return std::numeric_limits<To>::max();
        }
        return static_cast<To>(v);
    }
    else if constexpr (std::floating_point<From> && std::floating_point<To>) {
        if (v != v) {
            return To{0};
        }
        if constexpr (sizeof(From) > sizeof(To)) {
            constexpr auto lo =
                static_cast<From>(std::numeric_limits<To>::lowest());
            constexpr auto hi =
                static_cast<From>(std::numeric_limits<To>::max());
            if (v <= lo) {
                return std::numeric_limits<To>::lowest();
            }
            if (v >= hi) {
                return std::numeric_limits<To>::max();
            }
        }
        return static_cast<To>(v);
    }
    else {
        return static_cast<To>(v);
    }
}

} // namespace img
