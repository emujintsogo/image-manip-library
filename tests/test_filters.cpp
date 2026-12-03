#include <gtest/gtest.h>

#include "filters/grayscale.h"
#include "concepts.h"
#include "pixel.h"

static_assert(ImageFilter<GrayscaleFilter>);

TEST(FilterTest, AppliesGrayscale) {
    Image image(1, 2);

    image.at(0, 0) = Pixel{255, 0, 0};
    image.at(0, 1) = Pixel{0, 255, 0};

    GrayscaleFilter filter;
    Image result = filter(image);
    
    Pixel pixel1 = result.at(0, 0);
    Pixel pixel2 = result.at(0, 1);
    
    EXPECT_EQ(pixel1.r, pixel1.g);
    EXPECT_EQ(pixel1.g, pixel1.b);

    EXPECT_EQ(pixel2.r, pixel2.g);
    EXPECT_EQ(pixel2.g, pixel2.b);
}

TEST(FilterTest, GrayscaleDoesNotModifyOriginalImage) {
    Image image(1, 1);
    image.at(0, 0) = Pixel{255, 0, 0};

    GrayscaleFilter filter;
    Image result = filter(image);

    EXPECT_EQ(image.at(0, 0).r, 255);
    EXPECT_EQ(image.at(0, 0).g, 0);
    EXPECT_EQ(image.at(0, 0).b, 0);
}