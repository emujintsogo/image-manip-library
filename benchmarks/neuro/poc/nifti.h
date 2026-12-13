#pragma once

// Proof of concept: reads a brain scan straight from .nii or .nii.gz into a Volume.
// Only single-file, little-endian NIfTI-1 with one unscaled int16 volume, stored
// right-anterior-superior; anything it can tell is different stops with an error.
// (It doesn't read the orientation from the header yet, so it can't tell that.)

#include "volume.h"

#include <zlib.h>

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <limits>
#include <memory>
#include <span>
#include <stdexcept>

namespace poc {

template <typename T> T read_at(const std::array<char, 348>& header, std::size_t offset) {
    T value{};
    std::memcpy(&value, std::span(header).subspan(offset, sizeof(T)).data(), sizeof(T));
    return value;
}

inline Volume<Gray16s> load_nifti_int16(const std::filesystem::path& path) {
    static_assert(std::endian::native == std::endian::little, "reads little-endian files only");

    struct Close {
        void operator()(gzFile file) const { gzclose(file); }
    };
    const std::unique_ptr<gzFile_s, Close> file(gzopen(path.string().c_str(), "rb"));
    if (!file) {
        throw std::runtime_error("can't open " + path.string());
    }

    std::array<char, 348> header{};
    if (gzread(file.get(), header.data(), header.size()) != 348) {
        throw std::runtime_error("short NIfTI header");
    }
    if (read_at<std::int32_t>(header, 0) != 348 ||
        read_at<std::array<char, 4>>(header, 344) != std::array{'n', '+', '1', '\0'}) {
        throw std::runtime_error("not a little-endian single-file NIfTI-1");
    }

    const auto dims = read_at<std::array<std::int16_t, 8>>(header, 40);
    const auto datatype = read_at<std::int16_t>(header, 70);
    const auto pixdim = read_at<std::array<float, 8>>(header, 76);
    const auto vox_offset = read_at<float>(header, 108);
    const auto slope = read_at<float>(header, 112); // 0 means "not scaled"
    const auto inter = read_at<float>(header, 116);
    if (dims[0] < 3 || dims[1] < 1 || dims[2] < 1 || dims[3] < 1 || (dims[0] > 3 && dims[4] != 1)) {
        throw std::runtime_error("this proof of concept only reads one 3D volume");
    }
    if (datatype != 4 /* DT_INT16 */ || (slope != 0.0F && (slope != 1.0F || inter != 0.0F))) {
        throw std::runtime_error("this proof of concept only reads unscaled int16 voxels");
    }

    Volume<Gray16s> volume(static_cast<std::size_t>(dims[1]), static_cast<std::size_t>(dims[2]),
                           static_cast<std::size_t>(dims[3]), {pixdim[1], pixdim[2], pixdim[3]});
    const std::size_t bytes = volume.voxels().size_bytes();
    if (bytes > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
        throw std::runtime_error("this proof of concept only reads volumes under 2 GB");
    }
    if (gzseek(file.get(), static_cast<z_off_t>(vox_offset), SEEK_SET) < 348 ||
        gzread(file.get(), volume.voxels().data(), static_cast<unsigned>(bytes)) !=
            static_cast<int>(bytes)) {
        throw std::runtime_error("short NIfTI voxel data");
    }
    return volume;
}

} // namespace poc
