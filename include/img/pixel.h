#pragma once

#include "img/numeric.h"

#include <array>
#include <cassert>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace img {

template <typename P>
concept Pixel = std::regular<P> && std::is_trivially_copyable_v<P> &&
                std::is_standard_layout_v<P> &&
                requires {
                    typename P::channel_type;
                    requires ChannelValue<typename P::channel_type>;
                    { P::channels } -> std::convertible_to<std::size_t>;
                    typename std::integral_constant<
                        std::size_t, static_cast<std::size_t>(P::channels)>;
                } && (static_cast<std::size_t>(P::channels) >= 1) &&
                (sizeof(P) == static_cast<std::size_t>(P::channels) *
                                  sizeof(typename P::channel_type)) &&
                requires(P& p, const P& cp, std::size_t i) {
                    { p[i] } -> std::same_as<typename P::channel_type&>;
                    { cp[i] } -> std::same_as<const typename P::channel_type&>;
                };

template <typename P>
concept BytePixel =
    Pixel<P> && std::same_as<typename P::channel_type, std::uint8_t>;

template <typename P>
concept RgbPixel =
    Pixel<P> && (static_cast<std::size_t>(P::channels) >= 3) &&
    requires(P& p, const P& cp) {
        { p.r() } -> std::same_as<typename P::channel_type&>;
        { p.g() } -> std::same_as<typename P::channel_type&>;
        { p.b() } -> std::same_as<typename P::channel_type&>;
        { cp.r() } -> std::same_as<const typename P::channel_type&>;
        { cp.g() } -> std::same_as<const typename P::channel_type&>;
        { cp.b() } -> std::same_as<const typename P::channel_type&>;
    };

template <typename P>
concept AlphaPixel =
    RgbPixel<P> && (static_cast<std::size_t>(P::channels) == 4) &&
    requires(P& p, const P& cp) {
        { p.a() } -> std::same_as<typename P::channel_type&>;
        { cp.a() } -> std::same_as<const typename P::channel_type&>;
    };

template <Pixel P>
inline constexpr std::size_t color_channels_v =
    AlphaPixel<P> ? 3 : static_cast<std::size_t>(P::channels);

struct Gray {
    using channel_type = std::uint8_t;
    static constexpr std::size_t channels = 1;

    constexpr Gray() = default;
    constexpr explicit Gray(std::uint8_t v) noexcept : data_{v} {}

    [[nodiscard]] constexpr std::uint8_t& v() noexcept { return data_[0]; }
    [[nodiscard]] constexpr const std::uint8_t& v() const noexcept {
        return data_[0];
    }

    [[nodiscard]] constexpr std::uint8_t& operator[](std::size_t i) noexcept {
        assert(i < channels);
        return data_[i]; // NOLINT(cppcoreguidelines-pro-bounds-constant-array-index)
    }

    [[nodiscard]] constexpr const std::uint8_t&
    operator[](std::size_t i) const noexcept {
        assert(i < channels);
        return data_[i]; // NOLINT(cppcoreguidelines-pro-bounds-constant-array-index)
    }

    constexpr bool operator==(const Gray&) const = default;

private:
    std::array<channel_type, channels> data_{0};
};

struct Gray16 {
    using channel_type = std::uint16_t;
    static constexpr std::size_t channels = 1;

    constexpr Gray16() = default;
    constexpr explicit Gray16(std::uint16_t v) noexcept : data_{v} {}

    [[nodiscard]] constexpr std::uint16_t& v() noexcept { return data_[0]; }
    [[nodiscard]] constexpr const std::uint16_t& v() const noexcept {
        return data_[0];
    }

    [[nodiscard]] constexpr std::uint16_t& operator[](std::size_t i) noexcept {
        assert(i < channels);
        return data_[i]; // NOLINT(cppcoreguidelines-pro-bounds-constant-array-index)
    }

    [[nodiscard]] constexpr const std::uint16_t&
    operator[](std::size_t i) const noexcept {
        assert(i < channels);
        return data_[i]; // NOLINT(cppcoreguidelines-pro-bounds-constant-array-index)
    }

    constexpr bool operator==(const Gray16&) const = default;

private:
    std::array<channel_type, channels> data_{0};
};

struct RGB {
    using channel_type = std::uint8_t;
    static constexpr std::size_t channels = 3;

    constexpr RGB() = default;
    constexpr RGB(std::uint8_t r, std::uint8_t g, std::uint8_t b) noexcept
        : data_{r, g, b} {}

    [[nodiscard]] constexpr std::uint8_t& r() noexcept { return data_[0]; }
    [[nodiscard]] constexpr const std::uint8_t& r() const noexcept {
        return data_[0];
    }
    [[nodiscard]] constexpr std::uint8_t& g() noexcept { return data_[1]; }
    [[nodiscard]] constexpr const std::uint8_t& g() const noexcept {
        return data_[1];
    }
    [[nodiscard]] constexpr std::uint8_t& b() noexcept { return data_[2]; }
    [[nodiscard]] constexpr const std::uint8_t& b() const noexcept {
        return data_[2];
    }

    [[nodiscard]] constexpr std::uint8_t& operator[](std::size_t i) noexcept {
        assert(i < channels);
        return data_[i]; // NOLINT(cppcoreguidelines-pro-bounds-constant-array-index)
    }

    [[nodiscard]] constexpr const std::uint8_t&
    operator[](std::size_t i) const noexcept {
        assert(i < channels);
        return data_[i]; // NOLINT(cppcoreguidelines-pro-bounds-constant-array-index)
    }

    constexpr bool operator==(const RGB&) const = default;

private:
    std::array<channel_type, channels> data_{0, 0, 0};
};

struct RGBA {
    using channel_type = std::uint8_t;
    static constexpr std::size_t channels = 4;

    constexpr RGBA() = default;
    constexpr RGBA(std::uint8_t r, std::uint8_t g, std::uint8_t b,
                   std::uint8_t a = 255) noexcept
        : data_{r, g, b, a} {}

    [[nodiscard]] constexpr std::uint8_t& r() noexcept { return data_[0]; }
    [[nodiscard]] constexpr const std::uint8_t& r() const noexcept {
        return data_[0];
    }
    [[nodiscard]] constexpr std::uint8_t& g() noexcept { return data_[1]; }
    [[nodiscard]] constexpr const std::uint8_t& g() const noexcept {
        return data_[1];
    }
    [[nodiscard]] constexpr std::uint8_t& b() noexcept { return data_[2]; }
    [[nodiscard]] constexpr const std::uint8_t& b() const noexcept {
        return data_[2];
    }
    [[nodiscard]] constexpr std::uint8_t& a() noexcept { return data_[3]; }
    [[nodiscard]] constexpr const std::uint8_t& a() const noexcept {
        return data_[3];
    }

    [[nodiscard]] constexpr std::uint8_t& operator[](std::size_t i) noexcept {
        assert(i < channels);
        return data_[i]; // NOLINT(cppcoreguidelines-pro-bounds-constant-array-index)
    }

    [[nodiscard]] constexpr const std::uint8_t&
    operator[](std::size_t i) const noexcept {
        assert(i < channels);
        return data_[i]; // NOLINT(cppcoreguidelines-pro-bounds-constant-array-index)
    }

    constexpr bool operator==(const RGBA&) const = default;

private:
    std::array<channel_type, channels> data_{0, 0, 0, 255};
};

struct Rgb32f {
    using channel_type = float;
    static constexpr std::size_t channels = 3;

    constexpr Rgb32f() = default;
    constexpr Rgb32f(float r, float g, float b) noexcept : data_{r, g, b} {}

    [[nodiscard]] constexpr float& r() noexcept { return data_[0]; }
    [[nodiscard]] constexpr const float& r() const noexcept { return data_[0]; }
    [[nodiscard]] constexpr float& g() noexcept { return data_[1]; }
    [[nodiscard]] constexpr const float& g() const noexcept { return data_[1]; }
    [[nodiscard]] constexpr float& b() noexcept { return data_[2]; }
    [[nodiscard]] constexpr const float& b() const noexcept { return data_[2]; }

    [[nodiscard]] constexpr float& operator[](std::size_t i) noexcept {
        assert(i < channels);
        return data_[i]; // NOLINT(cppcoreguidelines-pro-bounds-constant-array-index)
    }

    [[nodiscard]] constexpr const float&
    operator[](std::size_t i) const noexcept {
        assert(i < channels);
        return data_[i]; // NOLINT(cppcoreguidelines-pro-bounds-constant-array-index)
    }

    constexpr bool operator==(const Rgb32f&) const = default;

private:
    std::array<channel_type, channels> data_{0.0F, 0.0F, 0.0F};
};

} // namespace img
