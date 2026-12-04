#include "img/io.h"

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <limits>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace img::detail {

LoadedBytes load_bytes(const std::filesystem::path &path, int desired_channels)
{
    if (desired_channels <= 0) {
        throw std::invalid_argument("Desired channel count must be positive");
    }

    int width = 0;
    int height = 0;
    int channels_in_file = 0;
    const std::string path_str = path.string();

    std::unique_ptr<unsigned char, decltype(&stbi_image_free)> raw(
        stbi_load(path_str.c_str(), &width, &height, &channels_in_file,
                  desired_channels),
        &stbi_image_free);

    if (raw == nullptr) {
        const char *reason = stbi_failure_reason();
        throw std::runtime_error(
            "Failed to load image '" + path_str +
            "': " + (reason != nullptr ? reason : "unknown error"));
    }

    if (width <= 0 || height <= 0) {
        throw std::runtime_error("Loaded image has invalid dimensions: " +
                                 path_str);
    }

    const auto w = static_cast<std::size_t>(width);
    const auto h = static_cast<std::size_t>(height);
    const auto c = static_cast<std::size_t>(desired_channels);

    if (w > std::numeric_limits<std::size_t>::max() / h / c) {
        throw std::length_error("Image dimensions are too large to load");
    }

    const std::size_t total_bytes = w * h * c;
    std::vector<std::uint8_t> bytes(total_bytes);
    std::memcpy(bytes.data(), raw.get(), total_bytes);

    return LoadedBytes{w, h, std::move(bytes)};
}

void save_bytes(const std::filesystem::path &path, std::size_t width,
                std::size_t height, int channels,
                std::span<const std::uint8_t> bytes)
{
    if (width == 0 || height == 0 || channels <= 0) {
        throw std::invalid_argument(
            "Image dimensions and channel count must be positive");
    }

    const auto c = static_cast<std::size_t>(channels);
    const auto max_int =
        static_cast<std::size_t>(std::numeric_limits<int>::max());

    if (height > max_int || width > max_int / c ||
        width > std::numeric_limits<std::size_t>::max() / height / c) {
        throw std::length_error("Image dimensions are too large to save");
    }

    if (bytes.size() != width * height * c) {
        throw std::invalid_argument(
            "Byte buffer size does not match image dimensions");
    }

    std::string ext = path.extension().string();
    for (char &ch : ext) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }

    const std::string path_str = path.string();
    const auto w = static_cast<int>(width);
    const auto h = static_cast<int>(height);

    int result = 0;
    if (ext == ".png") {
        result = stbi_write_png(path_str.c_str(), w, h, channels, bytes.data(),
                                w * channels);
    }
    else if (ext == ".jpg" || ext == ".jpeg") {
        result =
            stbi_write_jpg(path_str.c_str(), w, h, channels, bytes.data(), 95);
    }
    else if (ext == ".bmp") {
        result = stbi_write_bmp(path_str.c_str(), w, h, channels, bytes.data());
    }
    else {
        throw std::invalid_argument("Unsupported image extension: " + ext);
    }

    if (result == 0) {
        throw std::runtime_error("Failed to save image: " + path_str);
    }
}

} // namespace img::detail
