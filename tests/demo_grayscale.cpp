#include "io.h"
#include "filters/grayscale.h"

#include <iostream>

int main(int argc, char* argv[]) {
    if (argc > 3) {
        std::cerr << "Usage: demo_grayscale [input_img] [output_img]\n";
        return 1;
    }

    Image image = (argc < 2)
        ? load_image("examples/test-image.jpg")
        : load_image(argv[1]);

    GrayscaleFilter grayscale;
    Image result = grayscale(image);

    if (argc == 3) {  
        save_image(result, argv[2]);
    } else {
        save_image(result, "examples/output.jpg");
    }

    return 0;
}