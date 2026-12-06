#pragma once

#include "img/numeric.h"
#include "img/pixel.h"

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <limits>

namespace img {

namespace detail {

// shifts one channel by `amount` times the channel's full range, clamping at the
// channel limits instead of wrapping around (0-1 for float channels)
template <ChannelValue T>
[[nodiscard]] constexpr T brighten_channel(T value, float amount) noexcept {
    if constexpr (std::floating_point<T>) {
        return std::clamp(value + static_cast<T>(amount), T{0}, T{1});
    } else {
        constexpr auto full_range = static_cast<double>(std::numeric_limits<T>::max()) -
                                    static_cast<double>(std::numeric_limits<T>::min());
        return saturate_cast<T>(static_cast<double>(value) +
                                static_cast<double>(amount) * full_range);
    }
}

} // namespace detail

// Brightens a pixel by `amount`, a fraction of each channel's full range:
// 0.1F adds 10% (+25.5 on 8-bit channels), and a negative amount darkens.
// Only color channels change, so alpha stays the same.
//
//   image | img::Brightness{0.1F}
struct Brightness {
    float amount{0.0F};

    template <Pixel P> [[nodiscard]] constexpr P operator()(const P& p) const noexcept {
        P out = p;
        for (std::size_t c = 0; c < color_channels_v<P>; ++c) {
            out[c] = detail::brighten_channel(p[c], amount);
        }
        return out;
    }
};

} // namespace img
