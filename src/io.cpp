#include "img/io.h"

#include "stb_image.h"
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
    if (desired_channels < 1 || desired_channels > 4) {
        throw std::invalid_argument(
            "Desired channel count must be between 1 and 4");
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
    if (width == 0 || height == 0) {
        throw std::invalid_argument("Image dimensions must be positive");
    }
    if (channels < 1 || channels > 4) {
        throw std::invalid_argument("Channel count must be between 1 and 4");
    }

    const auto c = static_cast<std::size_t>(channels);
    const auto max_int =
        static_cast<std::size_t>(std::numeric_limits<int>::max());
    const std::size_t max_dim = max_int / 4;

    if (width > max_dim || height > max_dim ||
        width > std::numeric_limits<std::size_t>::max() / height / c) {
        throw std::length_error("Image dimensions are too large to save");
    }

    std::string ext = path.extension().string();
    for (char &ch : ext) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }

    const std::string path_str = path.string();
    if (ext.empty()) {
        throw std::invalid_argument("Missing image extension in path: " +
                                    path_str);
    }

    enum class Format { png, jpeg, bmp };
    Format format = Format::png;
    if (ext == ".png") {
        format = Format::png;
    }
    else if (ext == ".jpg" || ext == ".jpeg") {
        constexpr std::size_t max_jpeg_dim = 65535;
        if (width > max_jpeg_dim || height > max_jpeg_dim) {
            throw std::length_error("JPEG dimensions must not exceed 65535");
        }
        format = Format::jpeg;
    }
    else if (ext == ".bmp") {
        const auto w64 = static_cast<std::uint64_t>(width);
        const auto h64 = static_cast<std::uint64_t>(height);
        const std::uint64_t header_bytes =
            channels == 4 ? 14U + 108U : 14U + 40U;
        const std::uint64_t row_bytes =
            channels == 4 ? w64 * 4U : ((w64 * 3U + 3U) & ~std::uint64_t{3});
        const std::uint64_t bmp_size = header_bytes + row_bytes * h64;
        if (bmp_size >
            static_cast<std::uint64_t>(std::numeric_limits<int>::max())) {
            throw std::length_error(
                "BMP file size exceeds 32-bit signed int limit");
        }
        format = Format::bmp;
    }
    else {
        throw std::invalid_argument("Unsupported image extension '" + ext +
                                    "' in path: " + path_str);
    }

    if (bytes.size() != width * height * c) {
        throw std::invalid_argument(
            "Byte buffer size does not match image dimensions");
    }

    const auto w = static_cast<int>(width);
    const auto h = static_cast<int>(height);

    int result = 0;
    switch (format) {
    case Format::png:
        result = stbi_write_png(path_str.c_str(), w, h, channels, bytes.data(),
                                w * channels);
        break;
    case Format::jpeg:
        result =
            stbi_write_jpg(path_str.c_str(), w, h, channels, bytes.data(), 95);
        break;
    case Format::bmp:
        result = stbi_write_bmp(path_str.c_str(), w, h, channels, bytes.data());
        break;
    }

    if (result == 0) {
        throw std::runtime_error("Failed to save image: " + path_str);
    }
}

} // namespace img::detail
