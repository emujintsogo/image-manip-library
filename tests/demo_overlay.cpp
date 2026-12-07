#include "img/filters/overlay.h"
#include "img/io.h"
#include "img/pipeline.h"

#include <cstddef>
#include <cstdint>
#include <exception>
#include <iostream>
#include <span>
#include <string>

int main(int argc, char* argv[]) {
    try {
        const std::span<char*> args(argv, static_cast<std::size_t>(argc));

        if (args.size() > 7) {
            std::cerr << "Usage: demo_overlay [input_img] [output_img] [overlay_color_r] "
                         "[overlay_color_g] [overlay_color_b] [alpha]\n";
            return 1;
        }

        const char* input_path = args.size() < 2 ? "examples/test-image.jpg" : args[1];
        const char* output_path = args.size() >= 3 ? args[2] : "examples/output.jpg";

        img::RGB overlay_color{255, 0, 0};
        float alpha = 0.5f;

        if (args.size() >= 6) {
            overlay_color.r() = static_cast<std::uint8_t>(std::stoi(args[3]));
            overlay_color.g() = static_cast<std::uint8_t>(std::stoi(args[4]));
            overlay_color.b() = static_cast<std::uint8_t>(std::stoi(args[5]));
        }

        if (args.size() == 7) {
            alpha = std::stof(args[6]);
        }

        const auto image = img::load<img::RGB>(input_path);
        const img::ColorOverlayFilter filter{overlay_color, img::Opacity{alpha}};
        img::save(image | filter, output_path);
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << '\n';
        return 1;
    }

    return 0;
}
