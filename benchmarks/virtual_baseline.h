#pragma once

#include "img/pixel.h"
#include "img/types.h"

#include <cstdint>
#include <memory>

namespace img_bench {

struct VirtualRgbOp {
    VirtualRgbOp() = default;
    VirtualRgbOp(const VirtualRgbOp&) = delete;
    VirtualRgbOp& operator=(const VirtualRgbOp&) = delete;
    VirtualRgbOp(VirtualRgbOp&&) = delete;
    VirtualRgbOp& operator=(VirtualRgbOp&&) = delete;
    virtual ~VirtualRgbOp() = default;

    [[nodiscard]] virtual img::RGB apply(const img::RGB& pixel) const noexcept = 0;
};

[[nodiscard]] std::unique_ptr<VirtualRgbOp> make_virtual_overlay(img::RGB color,
                                                                 img::Opacity opacity);
[[nodiscard]] std::unique_ptr<VirtualRgbOp> make_virtual_brightness(float amount);
[[nodiscard]] std::unique_ptr<VirtualRgbOp> make_virtual_invert();
[[nodiscard]] std::unique_ptr<VirtualRgbOp> make_virtual_xor_mask(std::uint8_t mask);

} // namespace img_bench
