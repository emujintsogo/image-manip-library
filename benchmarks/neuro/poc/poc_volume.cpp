// Proof of concept for the "Next steps: neuroimaging" slide: a brain scan read
// straight from .nii.gz in C++, kept as one 3D buffer with its voxel spacing,
// and shown as axial, coronal and sagittal slices that are only strided
// img::ImageView objects into that buffer (no copies).
//
// It also shows that two other next steps fit today's design:
// - signed voxels: Gray16s (in volume.h) is defined outside the library and still
//   satisfies img::Pixel, because the concept accepts any integer channel
// - auto-windowing: the display window comes from the scan's histogram, with
//   the same rule nifti_to_raw.py applies in Python
//
// What it can't do yet: img's `|` only takes an Image, not a view, so the
// display table is applied with a small loop (apply_to_view) here.
//
// build: the poc_volume target in CMakeLists.txt (needs zlib)
// run:   ./build-bench/poc_volume scan.nii.gz out_dir

#include "nifti.h"
#include "volume.h"

#include "img/image.h"
#include "img/io.h"
#include "img/pixel.h"
#include "img/types.h"
#include "img/view.h"

#include <cinttypes>
#include <cstddef>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <vector>

int main(int argc, char** argv) try {
    if (argc != 3) {
        std::fprintf(stderr, "usage: %s scan.nii.gz out_dir\n", argv[0]);
        return 2;
    }
    const std::filesystem::path out_dir = argv[2];
    std::filesystem::create_directories(out_dir);

    const poc::Volume<poc::Gray16s> volume = poc::load_nifti_int16(argv[1]);
    const poc::Spacing s = volume.spacing();
    const poc::Window window = poc::auto_window(volume);
    const std::vector<img::Gray> table = poc::display_table(window, 0.6);
    const poc::Lookup lookup{table.data()};

    const std::size_t mid_x = volume.width() / 2;
    const std::size_t mid_y = volume.height() / 2;
    const std::size_t mid_z = volume.depth() / 2;

    // stored order is x right, y forward, z up; flip_view (also zero-copy) puts
    // forward and up at the top of the picture
    img::save(poc::apply_to_view(img::flip_view(volume.axial(mid_z), img::Axis::vertical), lookup),
              out_dir / "volume_axial.png");
    img::save(
        poc::apply_to_view(img::flip_view(volume.coronal(mid_y), img::Axis::vertical), lookup),
        out_dir / "volume_coronal.png");
    img::save(
        poc::apply_to_view(img::flip_view(volume.sagittal(mid_x), img::Axis::vertical), lookup),
        out_dir / "volume_sagittal.png");

    std::ofstream info(out_dir / "volume.txt");
    info << "size " << volume.width() << ' ' << volume.height() << ' ' << volume.depth() << '\n'
         << "spacing_mm " << s.x_mm << ' ' << s.y_mm << ' ' << s.z_mm << '\n'
         << "slices x " << mid_x << " y " << mid_y << " z " << mid_z << '\n'
         << "negatives " << window.negatives << '\n'
         << "auto_window shift " << window.shift << " lo " << window.lo << " hi " << window.hi
         << " head_min " << window.head_min << '\n';

    std::printf("read %s: %zux%zux%zu int16 voxels, %.3f x %.3f x %.3f mm\n", argv[1],
                volume.width(), volume.height(), volume.depth(), static_cast<double>(s.x_mm),
                static_cast<double>(s.y_mm), static_cast<double>(s.z_mm));
    std::printf("negative voxels: %" PRIu64 "\n", window.negatives);
    std::printf("auto window from the histogram: shift %d, window [%d, %d], head >= %d\n",
                window.shift, window.lo, window.hi, window.head_min);
    std::printf("wrote axial z=%zu, coronal y=%zu, sagittal x=%zu to %s\n", mid_z, mid_y, mid_x,
                out_dir.string().c_str());
    return 0;
} catch (const std::exception& e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
