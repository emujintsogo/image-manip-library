#include "filters/grayscale.h"
#include "img/io.h"
#include "img/pixel.h"

#include <cstddef>
#include <exception>
#include <iostream>
#include <span>

int main(int argc, char* argv[]) {
    try {
        const std::span<char*> args(argv, static_cast<std::size_t>(argc));

        if (args.size() > 3) {
            std::cerr << "Usage: demo_grayscale [input_img] [output_img]\n";
            return 1;
        }

        const char* input_path = args.size() < 2 ? "examples/test-image.jpg" : args[1];
        const char* output_path = args.size() == 3 ? args[2] : "examples/output.jpg";

        const auto loaded = img::load<img::RGB>(input_path);

        // Temporary bridge to legacy GrayscaleFilter until #26 migrates it to img::Image; remove
        // after
        Image legacy_in(loaded.width(), loaded.height());
        for (std::size_t y = 0; y < loaded.height(); ++y) {
            for (std::size_t x = 0; x < loaded.width(); ++x) {
                const auto& p = loaded(x, y);
                legacy_in.at(x, y) = Pixel{p.r(), p.g(), p.b()};
            }
        }

        const GrayscaleFilter grayscale;
        const Image legacy_out = grayscale(legacy_in);

        img::Image<img::RGB> result(legacy_out.width(), legacy_out.height());
        for (std::size_t y = 0; y < legacy_out.height(); ++y) {
            for (std::size_t x = 0; x < legacy_out.width(); ++x) {
                const Pixel& p = legacy_out.at(x, y);
                result(x, y) = img::RGB{p.r, p.g, p.b};
            }
        }

        img::save(result, output_path);
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
