#include "filters/grayscale.h"
#include "io.h"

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

        const Image image =
            (args.size() < 2) ? load_image("examples/test-image.jpg") : load_image(args[1]);

        const GrayscaleFilter grayscale;
        const Image result = grayscale(image);

        if (args.size() == 3) {
            save_image(result, args[2]);
        } else {
            save_image(result, "examples/output.jpg");
        }
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << '\n';
        return 1;
    }

    return 0;
}
