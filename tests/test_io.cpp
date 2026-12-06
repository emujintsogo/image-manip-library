#include "img/image.h"
#include "img/io.h"
#include "img/pixel.h"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <span>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

namespace {

class TempDir {
  public:
    TempDir() : path_(make_unique_path())
    {
        std::filesystem::create_directories(path_);
    }

    ~TempDir()
    {
        std::error_code ec;
        std::filesystem::remove_all(path_, ec);
    }

    TempDir(const TempDir &) = delete;
    TempDir &operator=(const TempDir &) = delete;
    TempDir(TempDir &&) = delete;
    TempDir &operator=(TempDir &&) = delete;

    [[nodiscard]] const std::filesystem::path &path() const noexcept
    {
        return path_;
    }

  private:
    static std::filesystem::path make_unique_path()
    {
        static std::atomic<std::size_t> counter{0};
        const auto timestamp =
            std::chrono::steady_clock::now().time_since_epoch().count();
        const std::size_t id = counter.fetch_add(1, std::memory_order_relaxed);
        return std::filesystem::temp_directory_path() /
               ("image_manip_test_io_" + std::to_string(timestamp) + "_" +
                std::to_string(id));
    }

    std::filesystem::path path_;
};

std::vector<std::uint8_t> read_file_bytes(const std::filesystem::path &path)
{
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        return {};
    }

    const std::streampos end_pos = file.tellg();
    if (end_pos <= 0) {
        return {};
    }

    const auto size = static_cast<std::size_t>(end_pos);
    file.seekg(0, std::ios::beg);

    std::vector<char> raw(size);
    file.read(raw.data(), static_cast<std::streamsize>(size));

    std::vector<std::uint8_t> result(size);
    for (std::size_t i = 0; i < size; ++i) {
        result[i] = static_cast<std::uint8_t>(raw[i]);
    }
    return result;
}

template <img::BytePixel P> img::Image<P> make_sample_image()
{
    img::Image<P> image(3, 2);
    for (std::size_t y = 0; y < image.height(); ++y) {
        for (std::size_t x = 0; x < image.width(); ++x) {
            const auto base = static_cast<std::uint8_t>((y * 3 + x) * 30 + 10);
            if constexpr (std::same_as<P, img::Gray>) {
                image.at(x, y) = img::Gray{base};
            }
            else if constexpr (std::same_as<P, img::RGB>) {
                image.at(x, y) =
                    img::RGB{base, static_cast<std::uint8_t>(base + 15),
                             static_cast<std::uint8_t>(base + 30)};
            }
            else if constexpr (std::same_as<P, img::RGBA>) {
                image.at(x, y) =
                    img::RGBA{base, static_cast<std::uint8_t>(base + 15),
                              static_cast<std::uint8_t>(base + 30),
                              static_cast<std::uint8_t>(200 + x * 10 + y * 5)};
            }
        }
    }
    return image;
}

template <typename P> class IoTypedTest : public ::testing::Test {};

using BytePixelTypes = ::testing::Types<img::Gray, img::RGB, img::RGBA>;
TYPED_TEST_SUITE(IoTypedTest, BytePixelTypes);

TYPED_TEST(IoTypedTest, PngRoundTrip)
{
    const TempDir temp_dir;
    const auto path = temp_dir.path() / "roundtrip.png";
    const auto original = make_sample_image<TypeParam>();

    img::save(original, path);
    const auto loaded = img::load<TypeParam>(path);

    EXPECT_EQ(loaded, original);
}

TEST(IoTest, SaveJpgWritesJpegMagicBytes)
{
    const TempDir temp_dir;
    const auto path = temp_dir.path() / "output.jpg";
    const auto original = make_sample_image<img::RGB>();

    img::save(original, path);
    const auto bytes = read_file_bytes(path);

    ASSERT_GE(bytes.size(), 4U);
    EXPECT_EQ(bytes[0], std::uint8_t{0xFF});
    EXPECT_EQ(bytes[1], std::uint8_t{0xD8});
    EXPECT_EQ(bytes[2], std::uint8_t{0xFF});

    const bool is_png = bytes[0] == std::uint8_t{0x89} &&
                        bytes[1] == static_cast<std::uint8_t>('P') &&
                        bytes[2] == static_cast<std::uint8_t>('N') &&
                        bytes[3] == static_cast<std::uint8_t>('G');
    EXPECT_FALSE(is_png);
}

TEST(IoTest, SaveBmpWritesBmpMagicBytes)
{
    const TempDir temp_dir;
    const auto path = temp_dir.path() / "output.bmp";
    const auto original = make_sample_image<img::RGB>();

    img::save(original, path);
    const auto bytes = read_file_bytes(path);

    ASSERT_GE(bytes.size(), 2U);
    EXPECT_EQ(bytes[0], static_cast<std::uint8_t>('B'));
    EXPECT_EQ(bytes[1], static_cast<std::uint8_t>('M'));
}

TEST(IoTest, UppercaseExtensionsWork)
{
    const TempDir temp_dir;
    const auto original = make_sample_image<img::RGB>();

    const auto png_path = temp_dir.path() / "UPPER.PNG";
    img::save(original, png_path);
    const auto loaded = img::load<img::RGB>(png_path);
    EXPECT_EQ(loaded, original);

    const auto jpg_path = temp_dir.path() / "UPPER.JPG";
    img::save(original, jpg_path);
    const auto jpg_bytes = read_file_bytes(jpg_path);
    ASSERT_GE(jpg_bytes.size(), 3U);
    EXPECT_EQ(jpg_bytes[0], std::uint8_t{0xFF});
    EXPECT_EQ(jpg_bytes[1], std::uint8_t{0xD8});
    EXPECT_EQ(jpg_bytes[2], std::uint8_t{0xFF});
}

TEST(IoTest, LoadMissingFileThrowsRuntimeError)
{
    const TempDir temp_dir;
    const auto missing = temp_dir.path() / "does_not_exist.png";
    EXPECT_THROW(static_cast<void>(img::load<img::RGB>(missing)),
                 std::runtime_error);
}

TEST(IoTest, SaveEmptyImageThrowsInvalidArgument)
{
    const TempDir temp_dir;
    const img::Image<img::RGB> empty;
    EXPECT_THROW(img::save(empty, temp_dir.path() / "empty.png"),
                 std::invalid_argument);
}

TEST(IoTest, SaveUnsupportedExtensionThrowsInvalidArgument)
{
    const TempDir temp_dir;
    const auto image = make_sample_image<img::RGB>();
    EXPECT_THROW(img::save(image, temp_dir.path() / "output.tiff"),
                 std::invalid_argument);
}

TEST(IoTest, SaveMissingExtensionThrowsInvalidArgumentWithPath)
{
    const TempDir temp_dir;
    const auto image = make_sample_image<img::RGB>();
    const auto path = temp_dir.path() / "no_extension";

    try {
        img::save(image, path);
        FAIL() << "Expected std::invalid_argument";
    }
    catch (const std::invalid_argument &e) {
        const std::string msg = e.what();
        EXPECT_NE(msg.find("Missing"), std::string::npos);
        EXPECT_NE(msg.find(path.string()), std::string::npos);
    }
}

TEST(IoTest, InvalidChannelCountThrowsInvalidArgument)
{
    const TempDir temp_dir;
    const auto path = temp_dir.path() / "out.png";
    const std::span<const std::uint8_t> empty_bytes{};

    EXPECT_THROW(img::detail::save_bytes(path, 1, 1, 0, empty_bytes),
                 std::invalid_argument);
    EXPECT_THROW(img::detail::save_bytes(path, 1, 1, 5, empty_bytes),
                 std::invalid_argument);
    EXPECT_THROW(static_cast<void>(img::detail::load_bytes(path, 0)),
                 std::invalid_argument);
    EXPECT_THROW(static_cast<void>(img::detail::load_bytes(path, 5)),
                 std::invalid_argument);
}

TEST(IoTest, SaveDimensionsExceedingStbLimitThrowLengthError)
{
    const TempDir temp_dir;
    const auto path = temp_dir.path() / "too_wide.png";
    const std::span<const std::uint8_t> empty_bytes{};
    const auto over_max =
        static_cast<std::size_t>(std::numeric_limits<int>::max() / 4) + 1;

    EXPECT_THROW(img::detail::save_bytes(path, over_max, 1, 3, empty_bytes),
                 std::length_error);
    EXPECT_THROW(img::detail::save_bytes(path, 1, over_max, 3, empty_bytes),
                 std::length_error);
}

TEST(IoTest, SaveJpegDimensionsExceeding16BitThrowLengthError)
{
    const TempDir temp_dir;
    const std::span<const std::uint8_t> empty_bytes{};

    EXPECT_THROW(
        img::detail::save_bytes(temp_dir.path() / "wide.jpg", 65536, 1, 3,
                                empty_bytes),
        std::length_error);
    EXPECT_THROW(
        img::detail::save_bytes(temp_dir.path() / "tall.jpeg", 1, 65536, 3,
                                empty_bytes),
        std::length_error);
}

TEST(IoTest, SaveBmpFileSizeOverflowThrowsLengthError)
{
    const TempDir temp_dir;
    const auto path = temp_dir.path() / "huge.bmp";
    const std::span<const std::uint8_t> empty_bytes{};

    // 30000 * 30000 * 3 = 2.7 GB > INT_MAX (also applies to 1-channel Gray,
    // which stb expands to 24bpp RGB in BMP).
    EXPECT_THROW(img::detail::save_bytes(path, 30000, 30000, 3, empty_bytes),
                 std::length_error);
    EXPECT_THROW(img::detail::save_bytes(path, 30000, 30000, 1, empty_bytes),
                 std::length_error);
    // 25000 * 25000 * 4 = 2.5 GB > INT_MAX (32bpp RGBA BMP).
    EXPECT_THROW(img::detail::save_bytes(path, 25000, 25000, 4, empty_bytes),
                 std::length_error);
}

} // namespace
