#include "img/io.h"
#include "img/pixel.h"

#include <cstddef>
#include <exception>
#include <iostream>
#include <span>

int main(int argc, char *argv[])
{
    if (argc != 3) {
        std::cerr << "Usage: copy_image <input> <output>\n";
        return 1;
    }

    const std::span<char *> args(argv, static_cast<std::size_t>(argc));

    try {
        const auto image = img::load<img::RGB>(args[1]);
        img::save(image, args[2]);
    }
    catch (const std::exception &e) {
        std::cerr << "Error: " << e.what() << '\n';
        return 1;
    }

    return 0;
}
