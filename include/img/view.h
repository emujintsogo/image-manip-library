#pragma once

#include "img/image.h"
#include "img/pixel.h"
#include "img/types.h"

#include <cassert>
#include <concepts>
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <type_traits>

namespace img {

// Non-owning two-dimensional strided view over pixels of type T (P or const P).
//
// Lifetime rule:
// - ImageView<T> borrows memory from an owning Image<P> or external buffer and
//   must never outlive its owner. Constructing a view from a temporary Image<P>
//   is deleted at compile time to prevent dangling views.
//
// Coordinate and stride convention:
// - Dimensions (width, height) and strides (stride_x, stride_y) are signed
//   std::ptrdiff_t values so subviews, flips, and 90-degree rotations run in
//   O(1) by adjusting the origin pointer and stride signs.
// - Pixel (x, y) is addressed at origin + y * stride_y + x * stride_x.
template <typename T>
    requires(!std::is_volatile_v<T> && Pixel<std::remove_const_t<T>>)
class ImageView {
public:
    using element_type = T;
    using value_type = std::remove_const_t<T>;
    using pixel_type = std::remove_const_t<T>;
    using pointer = T*;
    using reference = T&;
    using size_type = std::size_t;
    using difference_type = std::ptrdiff_t;

    constexpr ImageView() noexcept = default;

    // NOLINTNEXTLINE(cppcoreguidelines-explicit-constructor)
    ImageView(Image<pixel_type>& image) noexcept
        requires(!std::is_const_v<T>)
        : origin_(image.empty() ? nullptr : image.data()),
          width_(image.empty() ? 0 : to_extent(image.width())),
          height_(image.empty() ? 0 : to_extent(image.height())), stride_x_(image.empty() ? 0 : 1),
          stride_y_(image.empty() ? 0 : width_) {}

    // NOLINTNEXTLINE(cppcoreguidelines-explicit-constructor)
    ImageView(const Image<pixel_type>& image) noexcept
        requires(std::is_const_v<T>)
        : origin_(image.empty() ? nullptr : image.data()),
          width_(image.empty() ? 0 : to_extent(image.width())),
          height_(image.empty() ? 0 : to_extent(image.height())), stride_x_(image.empty() ? 0 : 1),
          stride_y_(image.empty() ? 0 : width_) {}

    // Prevent dangling views over temporary Image<P> objects at compile time.
    ImageView(Image<pixel_type>&&) = delete;
    ImageView(const Image<pixel_type>&&) = delete;

    // Implicit conversion from ImageView<P> to ImageView<const P>.
    template <typename U>
        requires(std::is_const_v<T> && std::same_as<U, pixel_type>)
    // NOLINTNEXTLINE(cppcoreguidelines-explicit-constructor)
    constexpr ImageView(const ImageView<U>& other) noexcept
        : origin_(other.data()), width_(other.width()), height_(other.height()),
          stride_x_(other.stride_x()), stride_y_(other.stride_y()) {}

    constexpr ImageView(T* origin, std::ptrdiff_t width, std::ptrdiff_t height)
        : ImageView(origin, width, height, 1, width) {}

    constexpr ImageView(T* origin, std::ptrdiff_t width, std::ptrdiff_t height,
                        std::ptrdiff_t row_stride)
        : ImageView(origin, width, height, 1, row_stride) {}

    constexpr ImageView(T* origin, std::ptrdiff_t width, std::ptrdiff_t height,
                        std::ptrdiff_t stride_x, std::ptrdiff_t stride_y)
        : origin_(origin), width_(width), height_(height), stride_x_(stride_x),
          stride_y_(stride_y) {
        if (width < 0 || height < 0) {
            throw std::invalid_argument("ImageView dimensions must be non-negative");
        }
        if ((width == 0) != (height == 0)) {
            throw std::invalid_argument(
                "ImageView dimensions must both be zero or both be positive");
        }
        if (width == 0) {
            origin_ = nullptr;
            stride_x_ = 0;
            stride_y_ = 0;
            return;
        }
        if (origin == nullptr) {
            throw std::invalid_argument(
                "ImageView origin pointer must not be null for non-empty view");
        }
    }

    [[nodiscard]] constexpr std::ptrdiff_t width() const noexcept { return width_; }
    [[nodiscard]] constexpr std::ptrdiff_t height() const noexcept { return height_; }
    [[nodiscard]] constexpr std::ptrdiff_t stride_x() const noexcept { return stride_x_; }
    [[nodiscard]] constexpr std::ptrdiff_t stride_y() const noexcept { return stride_y_; }
    [[nodiscard]] constexpr std::size_t size() const noexcept {
        return static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_);
    }
    [[nodiscard]] constexpr bool empty() const noexcept { return width_ == 0 || height_ == 0; }
    [[nodiscard]] constexpr bool is_contiguous() const noexcept {
        return empty() || (stride_x_ == 1 && stride_y_ == width_);
    }
    [[nodiscard]] constexpr T* data() const noexcept { return origin_; }

    [[nodiscard]] constexpr T& operator()(std::ptrdiff_t x, std::ptrdiff_t y) const noexcept {
        assert(origin_ != nullptr && x >= 0 && x < width_ && y >= 0 && y < height_);
        const std::ptrdiff_t offset = (y * stride_y_) + (x * stride_x_);
        // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
        return *(origin_ + offset);
    }

    [[nodiscard]] constexpr T& at(std::ptrdiff_t x, std::ptrdiff_t y) const {
        if (origin_ == nullptr || x < 0 || x >= width_ || y < 0 || y >= height_) {
            throw std::out_of_range("ImageView coordinates out of range");
        }
        const std::ptrdiff_t offset = (y * stride_y_) + (x * stride_x_);
        // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
        return *(origin_ + offset);
    }

    [[nodiscard]] constexpr ImageView<T> subview(std::ptrdiff_t x, std::ptrdiff_t y,
                                                 std::ptrdiff_t w, std::ptrdiff_t h) const {
        if (x < 0 || y < 0 || w < 0 || h < 0 || x > width_ || y > height_ || w > width_ - x ||
            h > height_ - y) {
            throw std::out_of_range("ImageView subview region out of range");
        }
        if ((w == 0) != (h == 0)) {
            throw std::invalid_argument(
                "ImageView subview dimensions must both be zero or both be positive");
        }
        if (w == 0 || origin_ == nullptr) {
            return ImageView<T>{};
        }
        const std::ptrdiff_t offset = (y * stride_y_) + (x * stride_x_);
        // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
        T* const sub_origin = origin_ + offset;
        return ImageView<T>(UncheckedTag{}, sub_origin, w, h, stride_x_, stride_y_);
    }

private:
    struct UncheckedTag {};

    constexpr ImageView(UncheckedTag, T* origin, std::ptrdiff_t width, std::ptrdiff_t height,
                        std::ptrdiff_t stride_x, std::ptrdiff_t stride_y) noexcept
        : origin_(origin), width_(width), height_(height), stride_x_(stride_x),
          stride_y_(stride_y) {}

    template <typename U> friend constexpr ImageView<U> flip_view(ImageView<U> view, Axis axis);

    template <typename U>
    friend constexpr ImageView<U> rotate90_view(ImageView<U> view, Direction dir);

    static std::ptrdiff_t to_extent(std::size_t n) noexcept {
        assert(n <= static_cast<std::size_t>(std::numeric_limits<std::ptrdiff_t>::max()));
        return static_cast<std::ptrdiff_t>(n);
    }

    T* origin_{nullptr};
    std::ptrdiff_t width_{0};
    std::ptrdiff_t height_{0};
    std::ptrdiff_t stride_x_{0};
    std::ptrdiff_t stride_y_{0};
};

template <Pixel P> ImageView(Image<P>&) -> ImageView<P>;

template <Pixel P> ImageView(const Image<P>&) -> ImageView<const P>;

template <Pixel P> ImageView(Image<P>&&) -> ImageView<const P>;

template <typename T>
    requires(!std::is_volatile_v<T> && Pixel<std::remove_const_t<T>>)
ImageView(T*, std::ptrdiff_t, std::ptrdiff_t) -> ImageView<T>;

template <typename T>
    requires(!std::is_volatile_v<T> && Pixel<std::remove_const_t<T>>)
ImageView(T*, std::ptrdiff_t, std::ptrdiff_t, std::ptrdiff_t) -> ImageView<T>;

template <typename T>
    requires(!std::is_volatile_v<T> && Pixel<std::remove_const_t<T>>)
ImageView(T*, std::ptrdiff_t, std::ptrdiff_t, std::ptrdiff_t, std::ptrdiff_t) -> ImageView<T>;

template <typename T>
[[nodiscard]] constexpr ImageView<T> subview(ImageView<T> view, std::ptrdiff_t x, std::ptrdiff_t y,
                                             std::ptrdiff_t w, std::ptrdiff_t h) {
    return view.subview(x, y, w, h);
}

template <Pixel P>
[[nodiscard]] ImageView<P> subview(Image<P>& image, std::ptrdiff_t x, std::ptrdiff_t y,
                                   std::ptrdiff_t w, std::ptrdiff_t h) {
    return ImageView<P>(image).subview(x, y, w, h);
}

template <Pixel P>
[[nodiscard]] ImageView<const P> subview(const Image<P>& image, std::ptrdiff_t x, std::ptrdiff_t y,
                                         std::ptrdiff_t w, std::ptrdiff_t h) {
    return ImageView<const P>(image).subview(x, y, w, h);
}

template <Pixel P>
ImageView<const P> subview(Image<P>&&, std::ptrdiff_t, std::ptrdiff_t, std::ptrdiff_t,
                           std::ptrdiff_t) = delete;

template <Pixel P>
ImageView<const P> subview(const Image<P>&&, std::ptrdiff_t, std::ptrdiff_t, std::ptrdiff_t,
                           std::ptrdiff_t) = delete;

template <typename T> [[nodiscard]] constexpr ImageView<T> flip_view(ImageView<T> view, Axis axis) {
    switch (axis) {
    case Axis::horizontal: {
        if (view.empty()) {
            return view;
        }
        const std::ptrdiff_t offset = (view.width() - 1) * view.stride_x();
        // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
        T* const new_origin = view.data() + offset;
        return ImageView<T>(typename ImageView<T>::UncheckedTag{}, new_origin, view.width(),
                            view.height(), -view.stride_x(), view.stride_y());
    }
    case Axis::vertical: {
        if (view.empty()) {
            return view;
        }
        const std::ptrdiff_t offset = (view.height() - 1) * view.stride_y();
        // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
        T* const new_origin = view.data() + offset;
        return ImageView<T>(typename ImageView<T>::UncheckedTag{}, new_origin, view.width(),
                            view.height(), view.stride_x(), -view.stride_y());
    }
    }

    throw std::invalid_argument("Unknown flip axis");
}

template <Pixel P> [[nodiscard]] ImageView<P> flip_view(Image<P>& image, Axis axis) {
    return flip_view(ImageView<P>(image), axis);
}

template <Pixel P> [[nodiscard]] ImageView<const P> flip_view(const Image<P>& image, Axis axis) {
    return flip_view(ImageView<const P>(image), axis);
}

template <Pixel P> ImageView<const P> flip_view(Image<P>&&, Axis) = delete;

template <Pixel P> ImageView<const P> flip_view(const Image<P>&&, Axis) = delete;

template <typename T>
[[nodiscard]] constexpr ImageView<T> rotate90_view(ImageView<T> view, Direction dir) {
    switch (dir) {
    case Direction::clockwise: {
        if (view.empty()) {
            return view;
        }
        const std::ptrdiff_t offset = (view.height() - 1) * view.stride_y();
        // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
        T* const new_origin = view.data() + offset;
        return ImageView<T>(typename ImageView<T>::UncheckedTag{}, new_origin, view.height(),
                            view.width(), -view.stride_y(), view.stride_x());
    }
    case Direction::counterclockwise: {
        if (view.empty()) {
            return view;
        }
        const std::ptrdiff_t offset = (view.width() - 1) * view.stride_x();
        // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
        T* const new_origin = view.data() + offset;
        return ImageView<T>(typename ImageView<T>::UncheckedTag{}, new_origin, view.height(),
                            view.width(), view.stride_y(), -view.stride_x());
    }
    }

    throw std::invalid_argument("Unknown rotation direction");
}

template <Pixel P> [[nodiscard]] ImageView<P> rotate90_view(Image<P>& image, Direction dir) {
    return rotate90_view(ImageView<P>(image), dir);
}

template <Pixel P>
[[nodiscard]] ImageView<const P> rotate90_view(const Image<P>& image, Direction dir) {
    return rotate90_view(ImageView<const P>(image), dir);
}

template <Pixel P> ImageView<const P> rotate90_view(Image<P>&&, Direction) = delete;

template <Pixel P> ImageView<const P> rotate90_view(const Image<P>&&, Direction) = delete;

template <typename T> [[nodiscard]] Image<std::remove_const_t<T>> materialize(ImageView<T> view) {
    using P = std::remove_const_t<T>;
    if (view.empty()) {
        return Image<P>{};
    }

    Image<P> out(static_cast<std::size_t>(view.width()), static_cast<std::size_t>(view.height()));
    for (std::ptrdiff_t y = 0; y < view.height(); ++y) {
        for (std::ptrdiff_t x = 0; x < view.width(); ++x) {
            out(static_cast<std::size_t>(x), static_cast<std::size_t>(y)) = view(x, y);
        }
    }
    return out;
}

} // namespace img
