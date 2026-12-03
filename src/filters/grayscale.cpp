#include "filters/grayscale.h"

#include <algorithm>
#include <cstdint>

Image GrayscaleFilter::operator()(const Image& image) const {
    Image output(image.width(), image.height());

    std::ranges::transform(
        image.pixels(),
        output.pixels().begin(),
        [](const Pixel& pixel) {
            auto gray = static_cast<std::uint8_t>(
            0.299 * pixel.r +
            0.587 * pixel.g +
            0.114 * pixel.b
            );

            return Pixel{gray, gray, gray};
        }
    );

    return output;
}