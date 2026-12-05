#pragma once

#include "image.h"
#include <concepts>

template <typename T>
concept ImageFilter = requires(const T& filter, const Image& image) {
    { filter(image) } -> std::same_as<Image>;
};