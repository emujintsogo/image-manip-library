# Tutorial

## Quick start

```cpp
#include "img/filters/brightness.h"
#include "img/filters/grayscale.h"
#include "img/io.h"
#include "img/pipeline.h"
#include "img/pixel.h"

#include <exception>
#include <iostream>

int main() {
    try {
        const auto image = img::load<img::RGB>("input.png");
        const auto gray = image | img::Brightness{0.1F} | img::Grayscale{};
        img::save(gray, "output.png");
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
```

The pipeline creates a brighter RGB image, then converts it to an `img::Image<img::Gray>`.
Loading and saving support PNG, JPEG, and BMP files. The pixel type passed to `img::load`
controls channel conversion.

## Load and save an image

Include `img/io.h` and choose the pixel type for loading:

```cpp
#include "img/io.h"
#include "img/pixel.h"

#include <filesystem>

img::Image<img::RGB> image =
    img::load<img::RGB>(std::filesystem::path{"input.png"});
img::save(image, std::filesystem::path{"copy.png"});
```

Supported save extensions are `.png`, `.jpg`, `.jpeg`, and `.bmp`. `img::load` has no default format parameter: the template type
determines the requested channel layout.

Handle file and encoder errors with `std::exception`:

```cpp
#include "img/io.h"

#include <exception>
#include <iostream>

try {
    const auto image = img::load<img::RGB>("photo.jpg");
    img::save(image, "photo-copy.bmp");
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
}
```

## Create and inspect pixels

```cpp
#include "img/image.h"
#include "img/pixel.h"

img::Image<img::RGB> image(2, 2, img::RGB{10, 20, 30});
image.at(1, 0) = img::RGB{255, 128, 64};
image(0, 1).r() = 200;
```

Use `at` when bounds should be checked. It throws `std::out_of_range`.

Every built-in pixel type has direct channel access:

```cpp
#include "img/pixel.h"

img::Gray gray{64};
img::Gray16 gray16{1000};
img::RGB rgb{255, 0, 128};
img::RGBA rgba{255, 0, 128, 200};
img::Rgb32f rgb32f{0.5F, 0.25F, 1.0F};
```

## Apply one point operation

```cpp
#include "img/filters/brightness.h"
#include "img/image.h"
#include "img/pipeline.h"
#include "img/pixel.h"

const img::Image<img::RGB> image(2, 1, img::RGB{100, 80, 200});
const img::Image<img::RGB> brighter =
    image | img::Brightness{0.2F};
```

`0.2F` changes each color channel by 20 percent of its range. Negative values
darken. Alpha on `RGBA` stays unchanged.

To invoke `Brightness` directly:

```cpp
#include "img/filters/brightness.h"
#include "img/pixel.h"

const img::RGB result =
    img::Brightness{0.2F}(img::RGB{100, 80, 200});
```

## Convert RGB to grayscale

```cpp
#include "img/filters/grayscale.h"
#include "img/image.h"
#include "img/pipeline.h"
#include "img/pixel.h"

img::Image<img::RGB> color(2, 1);
color(0, 0) = img::RGB{255, 0, 0};
color(1, 0) = img::RGB{0, 255, 0};

const img::Image<img::Gray> gray = color | img::Grayscale{};
```

`Grayscale` is a point operation, so it reads every pixel once and creates one
`Gray` image.

## Apply an overlay

```cpp
#include "img/filters/overlay.h"
#include "img/image.h"
#include "img/pipeline.h"
#include "img/pixel.h"
#include "img/types.h"

const img::ColorOverlayFilter red_overlay{
    img::RGB{255, 0, 0},
    img::Opacity{0.5F},
};
const img::Image<img::RGB> result =
    img::Image<img::RGB>{} | red_overlay;
```

This example starts with an empty image. For a non-empty image, the filter produces
a new RGB image. `Opacity` rejects values outside `[0.0F, 1.0F]`.

## Apply Gaussian blur

```cpp
#include "img/filters/gaussian.h"
#include "img/pipeline.h"
#include "img/pixel.h"
#include "img/types.h"

const img::Image<img::RGB> image(32, 24);
const auto blurred =
    image | img::GaussianBlur{img::Sigma{1.5}};
```

`Sigma` must be finite and positive. The implementation builds normalized
1D row and column kernels and applies them in two passes. For a symmetric Gaussian,
this is equivalent to direct 2D convolution.

Select a border policy:

```cpp
#include "img/border.h"
#include "img/filters/gaussian.h"
#include "img/types.h"

const img::GaussianBlur blur{
    img::Sigma{2.0},
    img::ReflectBorder{},
};
```

Gaussian blur preserves the input pixel type and returns a new image. 

## Flip and rotate

```cpp
#include "img/filters/transform.h"
#include "img/image.h"
#include "img/pipeline.h"
#include "img/pixel.h"
#include "img/types.h"

img::Image<img::RGB> image(3, 2);

const auto horizontal =
    image | img::Flip{img::Axis::horizontal};
const auto vertical =
    image | img::Flip{img::Axis::vertical};
const auto clockwise =
    image | img::Rotate90{img::Direction::clockwise};
const auto counterclockwise =
    image | img::Rotate90{img::Direction::counterclockwise};
```

Flip and rotate operations produce independent owning images.

## Build point-operation pipelines

```cpp
#include "img/filters/brightness.h"
#include "img/filters/grayscale.h"
#include "img/image.h"
#include "img/pipeline.h"
#include "img/pixel.h"

const img::Image<img::RGB> image(2, 1);

const auto gray =
    image | img::Brightness{0.1F} | img::Grayscale{};
```

Operations chain left-to-right. The final type is based on each operation:
RGB remains RGB for brightness, then becomes Gray for grayscale.

Point operations in the pipeline can be fused so that multiple stages inspect each
pixel in one pass:

```cpp
#include "img/filters/brightness.h"
#include "img/filters/grayscale.h"
#include "img/image.h"
#include "img/pipeline.h"
#include "img/pixel.h"

const img::Image<img::RGB> image(2, 1);
const auto fused =
    img::Brightness{0.1F} | img::Grayscale{};
const auto gray = image | fused;
```

## Write a custom point operation

```cpp
#include "img/image.h"
#include "img/pipeline.h"
#include "img/pixel.h"

#include <cstdint>

struct SetRed {
    std::uint8_t value;

    img::RGB operator()(const img::RGB& pixel) const {
        return img::RGB{value, pixel.g(), pixel.b()};
    }
};

int custom_pipeline() {
    const img::Image<img::RGB> image(2, 1);
    const auto result = image | SetRed{200};
    return result.empty() ? 1 : 0;
}
```

## Load, transform, and save

```cpp
#include "img/filters/brightness.h"
#include "img/filters/grayscale.h"
#include "img/filters/transform.h"
#include "img/io.h"
#include "img/pipeline.h"
#include "img/pixel.h"
#include "img/types.h"

#include <exception>
#include <iostream>

int main() {
    try {
        auto image = img::load<img::RGB>("input.png");
        const auto processed =
            image | img::Flip{img::Axis::horizontal}
                  | img::Brightness{0.1F}
                  | img::Grayscale{};
        img::save(processed, "output.png");
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
```
