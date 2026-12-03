#include "img/numeric.h"
#include "img/types.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
#include <stdexcept>

namespace {

static_assert(img::ChannelValue<std::uint8_t>);
static_assert(img::ChannelValue<std::uint16_t>);
static_assert(img::ChannelValue<float>);
static_assert(!img::ChannelValue<bool>);

static_assert(img::saturate_cast<std::uint8_t>(127.5f) == 128);
static_assert(img::saturate_cast<std::uint8_t>(-1) == 0);
static_assert(img::saturate_cast<std::uint8_t>(256) == 255);
static_assert(
    img::saturate_cast<std::uint8_t>(std::numeric_limits<float>::quiet_NaN()) ==
    0
);
static_assert(
    img::saturate_cast<std::uint8_t>(std::numeric_limits<float>::infinity()) ==
    255
);
static_assert(
    img::saturate_cast<std::uint8_t>(-std::numeric_limits<float>::infinity()) ==
    0
);

TEST(SaturateCastTest, ClampsIntegersToUint8Bounds)
{
    EXPECT_EQ(img::saturate_cast<std::uint8_t>(-1), 0);
    EXPECT_EQ(img::saturate_cast<std::uint8_t>(0), 0);
    EXPECT_EQ(img::saturate_cast<std::uint8_t>(128), 128);
    EXPECT_EQ(img::saturate_cast<std::uint8_t>(255), 255);
    EXPECT_EQ(img::saturate_cast<std::uint8_t>(256), 255);
    EXPECT_EQ(
        img::saturate_cast<std::uint8_t>(std::numeric_limits<int>::min()), 0
    );
    EXPECT_EQ(
        img::saturate_cast<std::uint8_t>(std::numeric_limits<int>::max()), 255
    );
}

TEST(SaturateCastTest, RoundsAndClampsFloatsToUint8)
{
    EXPECT_EQ(img::saturate_cast<std::uint8_t>(127.5f), 128);
    EXPECT_EQ(img::saturate_cast<std::uint8_t>(127.4f), 127);
    EXPECT_EQ(img::saturate_cast<std::uint8_t>(-0.6f), 0);
    EXPECT_EQ(img::saturate_cast<std::uint8_t>(1e30f), 255);
    EXPECT_EQ(img::saturate_cast<std::uint8_t>(-1e30f), 0);
    EXPECT_EQ(
        img::saturate_cast<std::uint8_t>(
            std::numeric_limits<float>::quiet_NaN()
        ),
        0
    );
    EXPECT_EQ(
        img::saturate_cast<std::uint8_t>(
            std::numeric_limits<float>::infinity()
        ),
        255
    );
    EXPECT_EQ(
        img::saturate_cast<std::uint8_t>(
            -std::numeric_limits<float>::infinity()
        ),
        0
    );
}

TEST(SaturateCastTest, ClampsToUint16Bounds)
{
    EXPECT_EQ(img::saturate_cast<std::uint16_t>(-1), 0);
    EXPECT_EQ(img::saturate_cast<std::uint16_t>(70000), 65535);
    EXPECT_EQ(img::saturate_cast<std::uint16_t>(65534.6), 65535);
    EXPECT_EQ(img::saturate_cast<std::uint16_t>(-1e30), 0);
    EXPECT_EQ(img::saturate_cast<std::uint16_t>(1e30), 65535);
    EXPECT_EQ(
        img::saturate_cast<std::uint16_t>(
            std::numeric_limits<double>::quiet_NaN()
        ),
        0
    );
    EXPECT_EQ(
        img::saturate_cast<std::uint16_t>(
            std::numeric_limits<double>::infinity()
        ),
        65535
    );
}

TEST(SaturateCastTest, ClampsSignedAndUnsignedIntegersSafely)
{
    EXPECT_EQ(img::saturate_cast<std::int8_t>(200U), 127);
    EXPECT_EQ(img::saturate_cast<std::int8_t>(-200), -128);
    EXPECT_EQ(img::saturate_cast<std::int8_t>(-0.5f), -1);
    EXPECT_EQ(img::saturate_cast<std::int8_t>(-127.6f), -128);
    EXPECT_EQ(img::saturate_cast<std::uint8_t>(std::uint16_t{500}), 255);
}

TEST(StrongTypesTest, SigmaAcceptsPositiveFiniteValues)
{
    const img::Sigma s{1.5};
    EXPECT_DOUBLE_EQ(s.value(), 1.5);
}

TEST(StrongTypesTest, SigmaRejectsInvalidValues)
{
    EXPECT_THROW(static_cast<void>(img::Sigma{0.0}), std::invalid_argument);
    EXPECT_THROW(static_cast<void>(img::Sigma{-1.0}), std::invalid_argument);
    EXPECT_THROW(
        static_cast<void>(img::Sigma{std::numeric_limits<double>::quiet_NaN()}),
        std::invalid_argument
    );
    EXPECT_THROW(
        static_cast<void>(img::Sigma{std::numeric_limits<double>::infinity()}),
        std::invalid_argument
    );
    EXPECT_THROW(
        static_cast<void>(img::Sigma{-std::numeric_limits<double>::infinity()}),
        std::invalid_argument
    );
}

TEST(StrongTypesTest, OpacityAcceptsUnitInterval)
{
    EXPECT_FLOAT_EQ(img::Opacity{0.0f}.value(), 0.0f);
    EXPECT_FLOAT_EQ(img::Opacity{0.5f}.value(), 0.5f);
    EXPECT_FLOAT_EQ(img::Opacity{1.0f}.value(), 1.0f);
}

TEST(StrongTypesTest, OpacityRejectsInvalidValues)
{
    EXPECT_THROW(static_cast<void>(img::Opacity{-0.01f}), std::invalid_argument);
    EXPECT_THROW(static_cast<void>(img::Opacity{1.01f}), std::invalid_argument);
    EXPECT_THROW(
        static_cast<void>(
            img::Opacity{std::numeric_limits<float>::quiet_NaN()}
        ),
        std::invalid_argument
    );
    EXPECT_THROW(
        static_cast<void>(
            img::Opacity{std::numeric_limits<float>::infinity()}
        ),
        std::invalid_argument
    );
    EXPECT_THROW(
        static_cast<void>(
            img::Opacity{-std::numeric_limits<float>::infinity()}
        ),
        std::invalid_argument
    );
}

TEST(StrongTypesTest, AxisAndDirectionEnumsAreDistinct)
{
    EXPECT_NE(img::Axis::horizontal, img::Axis::vertical);
    EXPECT_NE(img::Direction::clockwise, img::Direction::counterclockwise);
}

} // namespace
