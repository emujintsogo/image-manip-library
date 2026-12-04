#pragma once

#include "img/image.h"
#include "img/pixel.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <span>
#include <stdexcept>
#include <vector>

namespace img::detail {

struct LoadedBytes {
    std::size_t width;
    std::size_t height;
    std::vector<std::uint8_t> bytes;
};

[[nodiscard]] LoadedBytes load_bytes(const std::filesystem::path &path,
                                     int desired_channels);

void save_bytes(const std::filesystem::path &path, std::size_t width,
                std::size_t height, int channels,
                std::span<const std::uint8_t> bytes);

} // namespace img::detail

namespace img {

template <BytePixel P = RGB>
[[nodiscard]] Image<P> load(const std::filesystem::path &path)
{
    const detail::LoadedBytes loaded =
        detail::load_bytes(path, static_cast<int>(P::channels));
    Image<P> image(loaded.width, loaded.height);
    if (!loaded.bytes.empty()) {
        std::memcpy(image.data(), loaded.bytes.data(), loaded.bytes.size());
    }
    return image;
}

template <BytePixel P>
void save(const Image<P> &image, const std::filesystem::path &path)
{
    if (image.empty()) {
        throw std::invalid_argument("Cannot save an empty image");
    }

    const std::span<const std::uint8_t> bytes(
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
        reinterpret_cast<const std::uint8_t *>(image.data()),
        image.size() * P::channels);
    detail::save_bytes(path, image.width(), image.height(),
                       static_cast<int>(P::channels), bytes);
}

} // namespace img
