#include "virtual_baseline.h"

#include "img/filters/brightness.h"
#include "img/filters/overlay.h"

#include <cstdint>
#include <memory>

namespace img_bench {

namespace {

class VirtualOverlay final : public VirtualRgbOp {
public:
    VirtualOverlay(img::RGB color, img::Opacity opacity) : op_(color, opacity) {}

    [[nodiscard]] img::RGB apply(const img::RGB& pixel) const noexcept override {
        return op_(pixel);
    }

private:
    img::ColorOverlayFilter op_;
};

class VirtualBrightness final : public VirtualRgbOp {
public:
    explicit VirtualBrightness(float amount) : op_{amount} {}

    [[nodiscard]] img::RGB apply(const img::RGB& pixel) const noexcept override {
        return op_(pixel);
    }

private:
    img::Brightness op_;
};

class VirtualInvert final : public VirtualRgbOp {
public:
    [[nodiscard]] img::RGB apply(const img::RGB& pixel) const noexcept override {
        return img::RGB{static_cast<std::uint8_t>(255U - pixel.r()),
                        static_cast<std::uint8_t>(255U - pixel.g()),
                        static_cast<std::uint8_t>(255U - pixel.b())};
    }
};

class VirtualXorMask final : public VirtualRgbOp {
public:
    explicit VirtualXorMask(std::uint8_t mask) : mask_(mask) {}

    [[nodiscard]] img::RGB apply(const img::RGB& pixel) const noexcept override {
        return img::RGB{static_cast<std::uint8_t>(pixel.r() ^ mask_),
                        static_cast<std::uint8_t>(pixel.g() ^ mask_),
                        static_cast<std::uint8_t>(pixel.b() ^ mask_)};
    }

private:
    std::uint8_t mask_;
};

} // namespace

std::unique_ptr<VirtualRgbOp> make_virtual_overlay(img::RGB color, img::Opacity opacity) {
    return std::make_unique<VirtualOverlay>(color, opacity);
}

std::unique_ptr<VirtualRgbOp> make_virtual_brightness(float amount) {
    return std::make_unique<VirtualBrightness>(amount);
}

std::unique_ptr<VirtualRgbOp> make_virtual_invert() { return std::make_unique<VirtualInvert>(); }

std::unique_ptr<VirtualRgbOp> make_virtual_xor_mask(std::uint8_t mask) {
    return std::make_unique<VirtualXorMask>(mask);
}

} // namespace img_bench
