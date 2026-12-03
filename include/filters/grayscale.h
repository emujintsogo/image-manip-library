#pragma once

#include "image.h"

class GrayscaleFilter {
    public:
        Image operator()(const Image& image) const;
};