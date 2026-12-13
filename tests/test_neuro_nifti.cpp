#include "nifti.h"
#include "volume.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>

#include <zlib.h>

#include <gtest/gtest.h>

// Tests the proof-of-concept NIfTI reader on tiny files written here.

namespace {

// a little-endian NIfTI-1 file holding 3x2x1 int16 voxels: -1000, 1, 2, 3, 4, 5
struct TinyNifti {
    std::string bytes = std::string(352, '\0');

    TinyNifti() {
        put(0, std::int32_t{348});
        put(40, std::array<std::int16_t, 8>{3, 3, 2, 1, 1, 1, 1, 1});
        put(70, std::int16_t{4}); // int16
        put(76, std::array<float, 8>{1.0F, 1.0F, 1.25F, 1.5F, 0.0F, 0.0F, 0.0F, 0.0F});
        put(108, 352.0F);
        put(344, std::array<char, 4>{'n', '+', '1', '\0'});
        bytes.resize(352 + 12);
        put(352, std::array<std::int16_t, 6>{-1000, 1, 2, 3, 4, 5});
    }

    template <typename T> void put(std::size_t offset, const T& value) {
        std::memcpy(&bytes.at(offset), &value, sizeof(T));
    }
};

class NiftiTest : public testing::Test {
protected:
    void SetUp() override {
        const auto* info = testing::UnitTest::GetInstance()->current_test_info();
        path_ = std::filesystem::path(testing::TempDir()) / (std::string("nifti_") + info->name());
    }
    void TearDown() override { std::filesystem::remove(path_); }

    [[nodiscard]] poc::Volume<poc::Gray16s> load(const std::string& bytes) const {
        std::ofstream(path_, std::ios::binary) << bytes;
        return poc::load_nifti_int16(path_);
    }

    template <typename T>
    void expect_refused(std::size_t offset, const T& value, const std::string& reason) const {
        TinyNifti file;
        file.put(offset, value);
        try {
            static_cast<void>(load(file.bytes));
            ADD_FAILURE() << "accepted a file it should refuse: " << reason;
        } catch (const std::runtime_error& e) {
            EXPECT_NE(std::string(e.what()).find(reason), std::string::npos) << e.what();
        }
    }

    [[nodiscard]] const std::filesystem::path& path() const { return path_; }

private:
    std::filesystem::path path_;
};

void expect_tiny_volume(const poc::Volume<poc::Gray16s>& volume) {
    EXPECT_EQ(volume.width(), 3U);
    EXPECT_EQ(volume.height(), 2U);
    EXPECT_EQ(volume.depth(), 1U);
    EXPECT_EQ(volume.spacing().x_mm, 1.0F);
    EXPECT_EQ(volume.spacing().y_mm, 1.25F);
    EXPECT_EQ(volume.spacing().z_mm, 1.5F);
    EXPECT_EQ(volume.axial(0).at(0, 0).v(), -1000); // signed, so it isn't clipped
    EXPECT_EQ(volume.axial(0).at(2, 0).v(), 2);
    EXPECT_EQ(volume.axial(0).at(0, 1).v(), 3);
    EXPECT_EQ(volume.axial(0).at(2, 1).v(), 5);
}

TEST_F(NiftiTest, ReadsVoxelsAndSpacing) { expect_tiny_volume(load(TinyNifti{}.bytes)); }

TEST_F(NiftiTest, ReadsCompressedFiles) {
    const std::string bytes = TinyNifti{}.bytes;
    gzFile file = gzopen(path().string().c_str(), "wb");
    ASSERT_NE(file, nullptr);
    ASSERT_EQ(gzwrite(file, bytes.data(), static_cast<unsigned>(bytes.size())), 364);
    ASSERT_EQ(gzclose(file), Z_OK);

    expect_tiny_volume(poc::load_nifti_int16(path()));
}

TEST_F(NiftiTest, RefusesFilesItWouldReadWrongly) {
    expect_refused(0, std::int32_t{540}, "NIfTI-1");                          // NIfTI-2
    expect_refused(344, std::array<char, 4>{'n', 'i', '1', '\0'}, "NIfTI-1"); // two-file kind
    expect_refused(70, std::int16_t{16}, "int16");                            // float voxels
    expect_refused(112, 2.0F, "unscaled");
    expect_refused(112, std::array<float, 2>{1.0F, -1024.0F}, "unscaled"); // offset only
    expect_refused(40, std::array<std::int16_t, 5>{4, 3, 2, 1, 200}, "one 3D volume"); // fMRI
    expect_refused(42, std::int16_t{0}, "one 3D volume");
    expect_refused(42, std::int16_t{-3}, "one 3D volume");
    expect_refused(108, 0.0F, "voxel data"); // voxels inside the header
}

TEST_F(NiftiTest, RefusesMissingAndTruncatedFiles) {
    EXPECT_THROW(static_cast<void>(poc::load_nifti_int16("no/such/scan.nii")), std::runtime_error);

    const std::string bytes = TinyNifti{}.bytes;
    EXPECT_THROW(static_cast<void>(load(bytes.substr(0, 100))), std::runtime_error);
    EXPECT_THROW(static_cast<void>(load(bytes.substr(0, 360))), std::runtime_error);
}

} // namespace
