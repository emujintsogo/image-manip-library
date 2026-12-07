#include <gtest/gtest.h>

#include "img/filters/grayscale.h"
#include "img/image.h"
#include "img/pipeline.h"
#include "img/pixel.h"

static_assert(img::PointOp<img::Grayscale, img::RGB>);
static_assert(!img::PointOp<img::Grayscale, img::Gray>);
static_assert(!img::ImageFilter<img::Grayscale, img::RGB>);

TEST(GrayscaleTest, ConvertsRgbPixelsToGray) {
    img::Image<img::RGB> image(2, 1);
    image(0, 0) = img::RGB{255, 0, 0};
    image(1, 0) = img::RGB{0, 255, 0};

    const auto result = image | img::Grayscale{};

    img::Image<img::Gray> expected(2, 1);
    expected(0, 0) = img::Gray{76};
    expected(1, 0) = img::Gray{149};
    EXPECT_EQ(result, expected);
}

TEST(GrayscaleTest, DoesNotModifyOriginalImage) {
    const img::Image<img::RGB> image(1, 1, img::RGB{255, 0, 0});
    const auto result = image | img::Grayscale{};

    EXPECT_EQ(image(0, 0), (img::RGB{255, 0, 0}));
    EXPECT_EQ(result(0, 0), img::Gray{76});
}
