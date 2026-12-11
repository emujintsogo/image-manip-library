# Design Document

## Project goals

The library is designed to make common image operations explicit and type-safe in C++20.
The API should catch incompatible pixel and filter combinations at compile time, keep
coordinates and storage predictable, and allow callers to choose between owning images
and non-owning views.

The implementation has three main responsibilities:

1. Store pixels in an owning, two-dimensional container.
2. Apply typed operations to individual pixels or complete images.
3. Move bytes through supported file formats.

## Pixel types and compile-time layout

### Decision

Represent pixels as regular, standard-layout, trivially copyable C++ types with fixed,
contiguous channels.

### Rationale

Pixel types need to be copyable and representable in contiguous memory. 
Requiring trivially copyable and standard-layout storage keeps built-in and 
custom types usable with spans, views, I/O buffers, and value-based comparisons.


### Decision details

The library provides `Gray`, `Gray16`, `RGB`, `RGBA`, and `Rgb32f`. `RGB` and `RGBA`
use 8-bit channels, `Gray16` uses 16-bit channels, and `Rgb32f` uses `float` channels.

`ChannelValue` restricts channels to integer values other than `bool` or floating-point
values. `BytePixel<P>` identifies pixels that can be passed to the stb byte I/O layer.

## Strong parameter types

### Decision

Use `Sigma`, `Opacity`, `Axis`, and `Direction` instead of passing every parameter
as an unrestricted primitive.

### Rationale

`Opacity` must remain in `[0, 1]`, and `Sigma` must be finite and strictly positive. 

Enum types also keep transform directions distinct from ordinary integer values.


## Saturating channel conversion

### Decision

Use `saturate_cast<To, From>` whenever a value is converted between incompatible
channel types or ranges.

### Rationale

Direct C++ casts do not provide consistent saturation or rounding behavior across
signed, unsigned, and floating-point types.


## Owning image input and output

### Decision

Load and save files through `img::load<P>()` and `img::save()`, with stb as the
implementation dependency.

### Rationale

Callers should not manage stb allocations or format-specific byte layouts. The public
API expresses I/O in terms of `Image<P>` and a filesystem path, while the implementation
handles channel conversion and encoded data.

The supported formats are PNG, JPEG, and BMP.

### Edge conditions

The I/O boundary validates dimensions, channel counts, byte-buffer sizes, and format
limits. It converts invalid files and encoder failures into exceptions rather than
partially constructed images.


## Pipeline dispatch

### Decision

Model operations as two compile-time categories: `PointOp` and `ImageFilter`.

### Rationale

A point operation takes a pixel and returns a pixel.
An image filter takes an `Image<P>` and returns an image.
The concepts capture these signatures and return types, so incompatible operations
fail while constructing or calling a pipeline instead of at runtime.

The `Image | stage` overload is constrained rather than virtual. This keeps
pipeline expressions header-based and allows an operation to change pixel type, such
as RGB to Gray.

## Pipeline output allocation

### Decision

`transform_pixels()` creates one output image and performs one traversal of the source.
It is the implementation used when an image is combined with a point operation.

### Rationale

One allocation is sufficient because the output dimensions match the input dimensions
and the result type is inferred from `invoke_result`.

The empty-image case is handled before allocation. It returns an empty image of the
operation's result pixel type instead of constructing a `0 x 0` image as an error.


## Fused point pipelines

### Decision

Make `op1 | op2` produce `FusedPointOp<A, B>` rather than allocate an intermediate
image.

### Rationale

This decision separates pipeline construction from image traversal. The fused object
can be checked against the eventual pixel type, and applying it to an image evaluates
every stage within a single loop.

Compatibility is enforced: for example, the second operation must accept the first
operation's result pixel type.


## Built-in filter decisions

### Brightness

Brightness is represented as a fraction of the channel's range. This allows the same operation to work on `uint8_t`,
`uint16_t`, and floating-point channels.

The operation preserves RGBA alpha and clamps color channels to their valid range.
These rules keep `Brightness` a regular point operation and avoid special allocation
or whole-image logic.

### Grayscale

Grayscale converts RGB to a weighted 8-bit `Gray` value:
`0.299 R + 0.587 G + 0.114 B`.

Making it a point operation allows fusion with
brightness or custom RGB operations.


### Color overlay

The overlay API uses a strong `Opacity` type and blends each RGB channel independently.


### Owning transforms

`Flip` and `Rotate90` return new images. They do not mutate the source and can therefore
fit into pipelines.

## Convolution and Gaussian blur design

### Kernel representation

Fixed kernels use compile-time dimensions and weights, while `DynamicKernel` stores
runtime dimensions and weights. Both require positive odd width and height values.
They share `width`, `height`, `radius_x`, `radius_y`, and weighted indexing operations,
which lets convolution accept custom kernel types through `Kernel2D`.

Weight normalization is kernel-specific. The `Kernel2D` concept defines the interface;
it does not enforce that smoothing kernels sum to a particular value.

### Convolution result and precision

`convolve` accumulates every channel in `float` and converts once to the result pixel
type. The default result is the input pixel type. An explicit output type is supported
when it has the same channel count.

The result is written to a newly allocated image. Source reads therefore never observe
partially written output values.

### Gaussian implementation

Gaussian blur uses separable 1D row and column kernels instead of a direct 2D kernel.
The one-dimensional weights are symmetric and normalized. Weight construction uses
`double` for the initial Gaussian calculation, while the convolution pass stores them
as `float`.

The horizontal pass uses a floating-point intermediate pixel with the same channel
count. The vertical pass then converts to the original pixel type. This avoids repeated
integer conversion and keeps enough precision for 8-bit and floating-point output.

Separable convolution matches direct 2D convolution for symmetric Gaussian kernels.
Gaussian blur is an image filter because each output pixel depends on neighboring source
pixels.

## Non-owning view design

### Decision

Use `ImageView<T>` to represent image data with origin, dimensions, and signed X/Y
strides.

### Rationale

Signed strides allow flips and rotations to change the coordinate interpretation
without moving pixels or allocating a second image. Subviews can share the original
buffer.

Const templates provide read-only borrowing from mutable images, while mutable views
retain write access. Temporary ownership is rejected because a view cannot
outlive the image or external buffer it references.