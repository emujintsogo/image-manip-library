#include "flip.h"

#include <cstddef>
#include <stdexcept>

namespace img {

Image flip_horizontal(const Image& image) {
    const std::size_t width = image.width();
    const std::size_t height = image.height();

    Image output(width, height);

    for (std::size_t y = 0; y < height; y++) {
        for (std::size_t x = 0; x < width; x++) {
            output.at(width - 1 - x, y) = image.at(x, y);
        }
    }

    return output;
}

// TODO: flip vertical

}  