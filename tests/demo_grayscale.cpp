#include "img/filters/grayscale.h"
#include "img/io.h"
#include "img/pipeline.h"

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

        const auto result = img::load<img::RGB>(input_path) | img::Grayscale{};
        img::save(result, output_path);
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
