#pragma once

#include "img/image.h"
#include "img/pixel.h"

#include <concepts>
#include <functional>
#include <type_traits>

namespace img {

namespace detail {

template <typename T>
struct is_image : std::false_type {};

template <Pixel P>
struct is_image<Image<P>> : std::true_type {};

}

// any img::Image<P>, ignoring const and references
template <typename T>
concept AnyImage = detail::is_image<std::remove_cvref_t<T>>::value;

// one pixel in, one pixel out; the output pixel type may differ from P
// (e.g. RGB -> Gray)
template <typename Op, typename P>
concept PointOp =
    Pixel<P> && std::regular_invocable<const Op&, const P&> &&
    Pixel<std::remove_cvref_t<std::invoke_result_t<const Op&, const P&>>>;

// whole image in, whole image out (e.g. Flip, Rotate90, blur)
template <typename F, typename P>
concept ImageFilter =
    Pixel<P> && std::regular_invocable<const F&, const Image<P>&> &&
    AnyImage<std::invoke_result_t<const F&, const Image<P>&>>;

}
