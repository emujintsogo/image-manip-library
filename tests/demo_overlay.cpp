#include "io.h"
#include "filters/overlay.h"

#include <iostream>

int main(int argc, char* argv[]) {
    if (argc > 7) {
        std::cerr << "Usage: demo_overlay [input_img] [output_img] [overlay_color_r] [overlay_color_g] [overlay_color_b] [alpha]\n";
        return 1;
    }

    Image image = (argc < 2)
        ? load_image("examples/test-image.jpg")
        : load_image(argv[1]);

    Pixel overlay_color{255, 0, 0}; // Default to red
    float alpha = 0.5f; // Default alpha

    if (argc >= 6) {
        overlay_color.r = static_cast<std::uint8_t>(std::stoi(argv[3]));
        overlay_color.g = static_cast<std::uint8_t>(std::stoi(argv[4]));
        overlay_color.b = static_cast<std::uint8_t>(std::stoi(argv[5]));
    }

    if (argc == 7) {
        alpha = std::stof(argv[6]);
    }

    ColorOverlayFilter overlay_filter;
    Image result = overlay_filter(image, overlay_color, alpha);

    if (argc >= 3) {  
        save_image(result, argv[2]);
    } else {
        save_image(result, "examples/output.jpg");
    }

    return 0;
}
