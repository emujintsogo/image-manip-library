// Figure source for the "PointOp vs. ImageFilter" pipeline slide: runs a real
// img:: pipeline on the repo's test photo and saves each stage.
//
//   photo | (Brightness | Grayscale)   two point ops fused: one pass, pixel by pixel
//         | GaussianBlur{Sigma{3.0}}   an image filter: each pixel reads a 19x19 neighborhood
//
// It also checks that the fused point ops give the same image as applying
// them one after the other.
//
// build: the pipeline_example target in CMakeLists.txt
// run:   ./build-bench/pipeline_example assets/test-image.jpg out_dir

#include "img/filters/brightness.h"
#include "img/filters/gaussian.h"
#include "img/filters/grayscale.h"
#include "img/io.h"
#include "img/pipeline.h"

#include <cstdio>
#include <filesystem>

int main(int argc, char** argv) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: %s photo out_dir\n", argv[0]);
        return 2;
    }
    const std::filesystem::path out = argv[2];
    std::filesystem::create_directories(out);

    const auto photo = img::load<img::RGB>(argv[1]);

    // point ops: fused into one pass over the pixels
    const auto gray = photo | (img::Brightness{0.12F} | img::Grayscale{});
    // image filter: needs each pixel's neighbors
    const auto blurred = gray | img::GaussianBlur{img::Sigma{3.0}};

    const auto unfused = photo | img::Brightness{0.12F} | img::Grayscale{};
    if (!(unfused == gray)) {
        std::fprintf(stderr, "fused and unfused point ops differ\n");
        return 1;
    }

    img::save(photo, out / "pipeline_0_photo.png");
    img::save(gray, out / "pipeline_1_points.png");
    img::save(blurred, out / "pipeline_2_filter.png");
    std::printf("%zux%zu photo; fused point ops match the unfused result; wrote 3 stages to %s\n",
                photo.width(), photo.height(), out.string().c_str());
    return 0;
}
