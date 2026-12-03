#pragma once

#include "image.h"

class GrayscaleFilter {
    public:
        [[nodiscard]] Image operator()(const Image& image) const;
};