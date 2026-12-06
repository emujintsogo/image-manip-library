#pragma once

#include "img/image.h"
#include "img/pixel.h"

#include <algorithm>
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

// pixel type that Op produces from a P
template <typename Op, Pixel P>
    requires PointOp<Op, P>
using point_op_result_t =
    std::remove_cvref_t<std::invoke_result_t<const Op&, const P&>>;

// applies op to every pixel in one loop, with one output allocation
template <Pixel P, PointOp<P> Op>
[[nodiscard]] Image<point_op_result_t<Op, P>>
transform_pixels(const Image<P>& src, const Op& op)
{
    using Q = point_op_result_t<Op, P>;

    // Image<Q>(0, 0) throws, so an empty image stays empty
    if (src.empty()) {
        return Image<Q>{};
    }

    Image<Q> dst(src.width(), src.height());
    std::ranges::transform(src.pixels(), dst.pixels().begin(), std::cref(op));
    return dst;
}

// image | op: applies a point op to every pixel
template <Pixel P, PointOp<P> Op>
[[nodiscard]] Image<point_op_result_t<Op, P>> operator|(const Image<P>& image,
                                                        const Op& op)
{
    return transform_pixels(image, op);
}

// image | filter: applies a whole-image filter
//
// Anything that also works as a point op is used as a point op instead.
// PointOp is checked first, so a generic lambda like
// [](const auto& p) { ... } is never tried on a whole image.
template <Pixel P, typename F>
    requires(!PointOp<F, P>) && ImageFilter<F, P>
[[nodiscard]] auto operator|(const Image<P>& image, const F& filter)
{
    return std::invoke(filter, image);
}

// two point ops applied one after the other, as one point op:
// FusedPointOp{first, second}(p) == second(first(p))
template <typename A, typename B>
struct FusedPointOp {
    A first;
    B second;

    template <Pixel P>
        requires PointOp<A, P> && PointOp<B, point_op_result_t<A, P>>
    [[nodiscard]] auto operator()(const P& p) const
    {
        return std::invoke(second, std::invoke(first, p));
    }
};

// op1 | op2: fuses two point ops, so `image | (op1 | op2)` walks the image
// once with one output allocation. The ops are only checked when the result
// is applied to an image, because only then is the pixel type known.
//
// For ops declared outside namespace img, the first `op1 | op2` needs
// `using img::operator|;`, since argument-dependent lookup only searches
// the ops' own namespaces.
template <typename A, typename B>
    requires std::is_class_v<A> && std::is_class_v<B> && (!AnyImage<A>) &&
             (!AnyImage<B>) && (!Pixel<A>) && (!Pixel<B>) &&
             std::copy_constructible<A> && std::copy_constructible<B>
[[nodiscard]] FusedPointOp<A, B> operator|(const A& first, const B& second)
{
    return {first, second};
}

}
