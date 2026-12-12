# Manual

## Headers
| Header | Provides |
|---|---|
| [`img/types.h`](../include/img/types.h) | Strong parameter types and enums |
| [`img/numeric.h`](../include/img/numeric.h) | Channel conversion concept and `saturate_cast` |
| [`img/pixel.h`](../include/img/pixel.h) | Pixel concepts and pixel types |
| [`img/image.h`](../include/img/image.h) | Owning `Image<P>` container |
| [`img/view.h`](../include/img/view.h) | Non-owning `ImageView<T>` and view operations |
| [`img/io.h`](../include/img/io.h) | Image loading and saving |
| [`img/pipeline.h`](../include/img/pipeline.h) | Pipeline concepts and `operator\|` overloads |
| [`img/border.h`](../include/img/border.h) | Border policies for convolution |
| [`img/kernel.h`](../include/img/kernel.h) | Fixed and dynamic convolution kernels |
| [`img/filters/convolve.h`](../include/img/filters/convolve.h) | Generic 2D convolution |
| [`img/filters/gaussian.h`](../include/img/filters/gaussian.h) | Separable Gaussian blur |
| [`img/filters/brightness.h`](../include/img/filters/brightness.h) | `Brightness` point filter |
| [`img/filters/grayscale.h`](../include/img/filters/grayscale.h) | `Grayscale` point filter |
| [`img/filters/overlay.h`](../include/img/filters/overlay.h) | `ColorOverlayFilter` |
| [`img/filters/transform.h`](../include/img/filters/transform.h) | `Flip` and `Rotate90` image filters |

## Strong types

### `img::Sigma`

```cpp
explicit Sigma(double v);
double value() const noexcept;
```

Constructing a `Sigma` requires a finite, strictly positive value. It throws
`std::invalid_argument` otherwise.

### `img::Opacity`

```cpp
explicit Opacity(float v);
float value() const noexcept;
```

Constructing an `Opacity` requires `0 <= v <= 1`. It throws `std::invalid_argument`
otherwise.

### Enums

```cpp
enum class Axis { horizontal, vertical };
enum class Direction { clockwise, counterclockwise };
```

An enum value outside these enumerators is invalid for view and transform operations (throws `std::invalid_argument`).

## Numeric support

### `ChannelValue`

```cpp
template <typename T>
concept ChannelValue =
    integral excluding bool || floating_point;
```

### `saturate_cast`

```cpp
template <ChannelValue To, ChannelValue From>
constexpr To saturate_cast(From v) noexcept;
```

Converts a channel without wrapping. Floats values are rounded when converting
to an interger. Out-of-range values clamp to the destination limits. NaN becomes
zero.

## Pixel types

A pixel type must be regular, trivially copyable, standard-layout, and contiguous across its channels. It exposes `channel_type`, `channels`, and channel indexing.

The library includes:

- `Gray` 
- `Gray16`
- `RGB`
- `RGBA` 
- `Rgb32f` 

### Concepts

```cpp
template <typename P> concept Pixel;
template <typename P> concept BytePixel;
template <typename P> concept RgbPixel;
template <typename P> concept AlphaPixel;

template <Pixel P>
inline constexpr std::size_t color_channels_v;
```

## Owning images

```cpp
template <Pixel P = RGB>
class Image;
```

### Construction and state

```cpp
Image() = default;
Image(std::size_t width, std::size_t height, P fill = P{});

std::size_t width() const noexcept;
std::size_t height() const noexcept;
std::size_t size() const noexcept;
bool empty() const noexcept;
```

The default constructor is a `0 x 0` empty image. A sized constructor requires both
dimensions to be non-zero and their product to fit `std::size_t`. It throws
`std::invalid_argument` for zero dimensions, `std::length_error` for overflow, and may
throw `std::bad_alloc` for allocation failure.

### Pixel access

```cpp
P& at(std::size_t x, std::size_t y);
const P& at(std::size_t x, std::size_t y) const;
P& operator()(std::size_t x, std::size_t y) noexcept;
const P& operator()(std::size_t x, std::size_t y) const noexcept;
```

Coordinates use `(0, 0)` at the top-left. `at` throws `std::out_of_range` outside
`[0, width) x [0, height)`. The call operator has the precondition
`x < width && y < height`; violations are asserted.

### Rows and storage

```cpp
std::span<P> row(std::size_t y);
std::span<const P> row(std::size_t y) const;
std::span<P> pixels() noexcept;
std::span<const P> pixels() const noexcept;
P* data() noexcept;
const P* data() const noexcept;
bool operator==(const Image&) const = default;
```

Pixels are stored contiguously in row-major order. `row(y)` throws
`std::out_of_range` unless `y < height`.

## Views

```cpp
template <typename T>
    requires(!std::is_volatile_v<T> && Pixel<std::remove_const_t<T>>)
class ImageView;
```

`T` is `P` for mutable views or `const P` for read-only views. Views are non-owning,
trivially copyable, and must not outlive their source.

### Construction

```cpp
ImageView() noexcept;
ImageView(Image<P>& image) noexcept;            
ImageView(const Image<P>& image) noexcept;      
ImageView(T* origin, std::ptrdiff_t width, std::ptrdiff_t height);
ImageView(T* origin, std::ptrdiff_t width, std::ptrdiff_t height,
          std::ptrdiff_t row_stride);
ImageView(T* origin, std::ptrdiff_t width, std::ptrdiff_t height,
          std::ptrdiff_t stride_x, std::ptrdiff_t stride_y);
```

The raw constructor throws `std::invalid_argument` for negative dimensions, mismatched
zero/nonzero dimensions, or a null origin for a non-empty view. Views from temporary
owning images are deleted.

### Access

```cpp
std::ptrdiff_t width() const noexcept;
std::ptrdiff_t height() const noexcept;
std::ptrdiff_t stride_x() const noexcept;
std::ptrdiff_t stride_y() const noexcept;
std::size_t size() const noexcept;
bool empty() const noexcept;
bool is_contiguous() const noexcept;
T* data() const noexcept;
T& operator()(std::ptrdiff_t x, std::ptrdiff_t y) const noexcept;
T& at(std::ptrdiff_t x, std::ptrdiff_t y) const;
```

`at` throws `std::out_of_range` outside the view. The call operator requires a valid
coordinate and is asserted.

### View operations

```cpp
ImageView<T> subview(std::ptrdiff_t x, std::ptrdiff_t y,
                     std::ptrdiff_t w, std::ptrdiff_t h) const;
template <typename T> ImageView<T> subview(...);
template <Pixel P> ImageView<P> subview(Image<P>&, ...);
template <Pixel P> ImageView<const P> subview(const Image<P>&, ...);

template <typename T>
ImageView<T> flip_view(ImageView<T>, Axis);
template <Pixel P> ImageView<P> flip_view(Image<P>&, Axis);
template <Pixel P> ImageView<const P> flip_view(const Image<P>&, Axis);

template <typename T>
ImageView<T> rotate90_view(ImageView<T>, Direction);
template <Pixel P> ImageView<P> rotate90_view(Image<P>&, Direction);
template <Pixel P> ImageView<const P> rotate90_view(const Image<P>&, Direction);

template <typename T>
Image<std::remove_const_t<T>> materialize(ImageView<T>);
```

`subview` throws `std::out_of_range` for a region outside the view and
`std::invalid_argument` if only one subview dimension is zero. `flip_view` and
`rotate90_view` throw `std::invalid_argument` for an invalid enum value.
Views over temporary images are rejected by deleted overloads.

## Loading and saving

```cpp
template <BytePixel P = RGB>
Image<P> load(const std::filesystem::path& path);

template <BytePixel P>
void save(const Image<P>& image, const std::filesystem::path& path);
```

`P` must be a byte pixel. Loading/saving formats are selected from `.png`, `.jpg`,
`.jpeg`, and `.bmp`.

`load` throws `std::runtime_error` if the file cannot be loaded or has invalid
dimensions, and may throw `std::length_error` for dimensions too large for storage.
`save` throws `std::invalid_argument` for an empty image, missing/unsupported
extension, or invalid channel buffer; `std::length_error` for implementation limits;
and `std::runtime_error` if the encoder fails.

## Pipelines

### Concepts

```cpp
template <typename T>
concept AnyImage;

template <typename Op, typename P>
concept PointOp =
    Pixel<P> &&
    std::regular_invocable<const Op&, const P&> &&
    Pixel<std::remove_cvref_t<std::invoke_result_t<const Op&, const P&>>>;

template <typename F, typename P>
concept ImageFilter =
    Pixel<P> &&
    std::regular_invocable<const F&, const Image<P>&> &&
    AnyImage<std::invoke_result_t<const F&, const Image<P>&>>;

template <typename Op, Pixel P>
    requires PointOp<Op, P>
using point_op_result_t =
    std::remove_cvref_t<std::invoke_result_t<const Op&, const P&>>;
```

Point operations are const-callable and produce a pixel. Whole-image operations are
const-callable and produce an `Image<P>`-derived result for the input pixel type.

### Operations

```cpp
template <Pixel P, PointOp<P> Op>
Image<point_op_result_t<Op, P>>
transform_pixels(const Image<P>& src, const Op& op);

template <Pixel P, PointOp<P> Op>
Image<point_op_result_t<Op, P>>
operator|(const Image<P>& image, const Op& op);

template <Pixel P, typename F>
    requires(!PointOp<F, P>) && ImageFilter<F, P>
auto operator|(const Image<P>& image, const F& filter);

template <typename A, typename B>
FusedPointOp<A, B> operator|(const A& first, const B& second);
```

The overload set is constrained by concepts. An object satisfying both `PointOp`
and `ImageFilter` is interpreted as a point operation.

### `FusedPointOp`

```cpp
template <typename A, typename B>
struct FusedPointOp {
    A first;
    B second;

    template <Pixel P>
        requires PointOp<A, P> &&
                 PointOp<B, point_op_result_t<A, P>>
    auto operator()(const P& p) const;
};
```

`FusedPointOp<A, B>{}(p)` evaluates `second(first(p))`. Invalid stage combinations
are rejected when applied to an image or pixel type.

## Filters

### `Brightness`

```cpp
struct Brightness {
    float amount{0.0F};

    template <Pixel P>
    constexpr P operator()(const P& p) const noexcept;
};
```

`amount` is a fraction of each channel's full range. `0.1F` means 10%; positive
values brighten and negative values darken. For RGBA, only color channels change.
Alpha and the format of integer or floating channels are preserved. Out-of-range
channel results clamp.

### `Grayscale`

```cpp
struct Grayscale {
    constexpr Gray operator()(const RGB& pixel) const noexcept;
};
```

It implements a weighted RGB conversion: `0.299 R + 0.587 G + 0.114 B`.

### `ColorOverlayFilter`

```cpp
class ColorOverlayFilter {
public:
    ColorOverlayFilter(RGB color, Opacity opacity);
    RGB operator()(const RGB& pixel) const;
};
```

The constructor throws `std::invalid_argument` if `Opacity` is outside `[0, 1]`.
Each result channel is the opacity-weighted blend of the source and overlay channel,
rounded to the nearest integer.

### `Flip`

```cpp
struct Flip {
    Axis axis{Axis::horizontal};

    template <Pixel P>
    Image<P> operator()(const Image<P>& src) const;
};
```

Horizontal flips reverse each row. Vertical flips reverse the row order. It returns
an independent image and throws `std::invalid_argument` for an invalid `Axis`.

### `Rotate90`

```cpp
struct Rotate90 {
    Direction dir{Direction::clockwise};

    template <Pixel P>
    Image<P> operator()(const Image<P>& src) const;
};
```

The result dimensions are `(height, width)`. It throws `std::invalid_argument` for an invalid
`Direction`. Empty images remain empty.

## Border policies

### `img::BorderPolicy`

```cpp
template <typename B>
concept BorderPolicy =
    std::regular<B> &&
    requires(const B& policy, std::ptrdiff_t coord, std::ptrdiff_t extent) {
        { policy(coord, extent) } -> std::same_as<std::ptrdiff_t>;
    };
```

The policy maps an out-of-range coordinate to an in-range coordinate. `extent` must
be positive.

### `img::ClampBorder`

```cpp
struct ClampBorder {
    std::ptrdiff_t operator()(std::ptrdiff_t coord,
                              std::ptrdiff_t extent) const noexcept;
};
```

Repeats the nearest edge coordinate.

### `img::ReflectBorder`

```cpp
struct ReflectBorder {
    std::ptrdiff_t operator()(std::ptrdiff_t coord,
                              std::ptrdiff_t extent) const noexcept;
};
```

Reflects coordinates across image edges.

### `img::WrapBorder`

```cpp
struct WrapBorder {
    std::ptrdiff_t operator()(std::ptrdiff_t coord,
                              std::ptrdiff_t extent) const noexcept;
};
```

Wraps coordinates periodically.

## Convolution kernels

### `img::Kernel2D`

```cpp
template <typename K>
concept Kernel2D = requires(const K& k,
                            std::ptrdiff_t kx,
                            std::ptrdiff_t ky) {
    { k.width() } -> std::same_as<std::ptrdiff_t>;
    { k.height() } -> std::same_as<std::ptrdiff_t>;
    { k.radius_x() } -> std::same_as<std::ptrdiff_t>;
    { k.radius_y() } -> std::same_as<std::ptrdiff_t>;
    { k(kx, ky) } -> std::convertible_to<float>;
};
```

Kernel widths and heights must be positive odd integers.

### `img::FixedKernel<W, H>`

```cpp
template <std::size_t W, std::size_t H>
class FixedKernel;

constexpr FixedKernel() = default;
constexpr explicit FixedKernel(
    const std::array<float, W * H>& weights) noexcept;

std::ptrdiff_t width() const noexcept;
std::ptrdiff_t height() const noexcept;
std::ptrdiff_t radius_x() const noexcept;
std::ptrdiff_t radius_y() const noexcept;
float operator()(std::ptrdiff_t kx, std::ptrdiff_t ky) const noexcept;
float at(std::ptrdiff_t kx, std::ptrdiff_t ky) const;
```

`W` and `H` must be positive odd compile-time sizes. `at()` throws
`std::out_of_range` outside the kernel. The call operator requires valid coordinates
and uses an assertion.

### `img::DynamicKernel`

```cpp
DynamicKernel(std::ptrdiff_t width,
              std::ptrdiff_t height,
              std::vector<float> weights);
DynamicKernel(std::ptrdiff_t width,
              std::ptrdiff_t height,
              float fill = 0.0F);

std::ptrdiff_t width() const noexcept;
std::ptrdiff_t height() const noexcept;
std::ptrdiff_t radius_x() const noexcept;
std::ptrdiff_t radius_y() const noexcept;
float operator()(std::ptrdiff_t kx, std::ptrdiff_t ky) const noexcept;
float at(std::ptrdiff_t kx, std::ptrdiff_t ky) const;
```

Width and height must be positive odd integers. Construction throws
`std::invalid_argument` for even, negative, or mismatched dimensions/weights and
`std::length_error` if dimensions overflow `std::size_t`. `at()` throws
`std::out_of_range` for invalid coordinates.

### Kernel helpers

```cpp
FixedKernel<1, 1> identity() noexcept;
DynamicKernel box(std::ptrdiff_t n);
```

`identity()` returns a single weight of `1.0F`. `box(n)` requires a positive odd
`n` and returns equal weights of `1 / (n * n)`. Invalid `n` throws
`std::invalid_argument`.

## Convolution

### `convolve`

```cpp
template <typename OutPixel = void,
          Pixel P,
          Kernel2D K,
          BorderPolicy B = ClampBorder>
Image<std::conditional_t<std::is_void_v<OutPixel>, P, OutPixel>>
convolve(ImageView<const P> src, const K& kernel, B border = B{});

template <typename OutPixel = void,
          Pixel P,
          Kernel2D K,
          BorderPolicy B = ClampBorder>
Image<std::conditional_t<std::is_void_v<OutPixel>, P, OutPixel>>
convolve(const Image<P>& src, const K& kernel, B border = B{});
```

Convolution computes a 2D spatial cross-correlation:

```text
dst(x, y) =
    sum(kernel(kx, ky) *
        src(border(x + kx - radius_x), border(y + ky - radius_y)))
```

The source is read through `ImageView<const P>`. A new image is allocated, each
channel is accumulated in `float`, and the result is converted once with
`saturate_cast`.

The explicit `OutPixel` template argument is optional. It must be a `Pixel` with the
same channel count as `P`. Empty views and images produce an empty result.

### `Convolve`

```cpp
template <Kernel2D K, BorderPolicy B = ClampBorder>
struct Convolve {
    K kernel;
    B border{};

    template <Pixel P>
    Image<P> operator()(ImageView<const P> src) const;

    template <Pixel P>
    Image<P> operator()(const Image<P>& src) const;
};
```

`Convolve<K, B>` is a reusable image filter and can be used with `operator|`.

## Gaussian blur

### `gaussian_1d_row`

```cpp
DynamicKernel gaussian_1d_row(Sigma sigma);
```

Returns a normalized odd-width horizontal Gaussian kernel.

### `gaussian_1d_col`

```cpp
DynamicKernel gaussian_1d_col(Sigma sigma);
```

Returns a normalized odd-height vertical Gaussian kernel.

### `gaussian_2d`

```cpp
DynamicKernel gaussian_2d(Sigma sigma);
```

Returns a normalized symmetric 2D Gaussian kernel. It throws `std::length_error` if
the square kernel size overflows `std::size_t`.

All Gaussian kernel helpers require `Sigma` to be finite and strictly positive.
Invalid sigma is rejected by `Sigma` construction.

### `GaussianBlur`

```cpp
template <BorderPolicy B = ClampBorder>
struct GaussianBlur {
    Sigma sigma{1.0};
    B border{};

    template <Pixel P>
    Image<P> operator()(ImageView<const P> src) const;

    template <Pixel P>
    Image<P> operator()(const Image<P>& src) const;
};

GaussianBlur(Sigma) -> GaussianBlur<ClampBorder>;
template <BorderPolicy B>
GaussianBlur(Sigma, B) -> GaussianBlur<B>;
```

`GaussianBlur` is an image filter (not a point operation). It applies a horizontal
1D kernel followed by a vertical 1D kernel. Both passes use the selected border
policy.

The horizontal pass accumulates into a floating-point intermediate pixel with the
same channel count, and the vertical pass converts back to `P`. Empty input stays
empty. Unsupported or invalid sigma values throw through `Sigma` or
`std::length_error` for an excessive kernel radius.