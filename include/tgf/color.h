#pragma once
#include <cstdint>

namespace tgf {

struct Color {
    std::uint8_t r = 0, g = 0, b = 0, a = 255;
};

// Pixel layout used by the CPU framebuffer (and Windows DIBs): 0xAARRGGBB.
constexpr std::uint32_t pack_bgra(Color c) noexcept {
    return (std::uint32_t{c.a} << 24) | (std::uint32_t{c.r} << 16) |
           (std::uint32_t{c.g} << 8) | std::uint32_t{c.b};
}

} // namespace tgf
