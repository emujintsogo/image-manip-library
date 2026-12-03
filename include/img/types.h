#pragma once

#include <cmath>
#include <stdexcept>

namespace img {

class Sigma {
public:
    explicit Sigma(double v) : value_{v}
    {
        if (!(v > 0.0) || !std::isfinite(v)) {
            throw std::invalid_argument(
                "Sigma must be finite and strictly positive"
            );
        }
    }

    [[nodiscard]] double value() const noexcept
    {
        return value_;
    }

private:
    double value_;
};

class Opacity {
public:
    explicit Opacity(float v) : value_{v}
    {
        if (!(0.0f <= v && v <= 1.0f)) {
            throw std::invalid_argument(
                "Opacity must be within [0.0, 1.0]"
            );
        }
    }

    [[nodiscard]] float value() const noexcept
    {
        return value_;
    }

private:
    float value_;
};

enum class Axis {
    horizontal,
    vertical
};

enum class Direction {
    clockwise,
    counterclockwise
};

} // namespace img
