#pragma once
#include <algorithm>
#include <cmath>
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

// Linear-light color: blend and interpolate in this space, not in sRGB.
struct LinearColor {
    float r = 0, g = 0, b = 0, a = 1;
};

inline float srgb_to_linear(float v) noexcept {
    return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f);
}
inline float linear_to_srgb(float v) noexcept {
    return v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow(v, 1.0f / 2.4f) - 0.055f;
}
inline LinearColor to_linear(Color c) noexcept {
    return {srgb_to_linear(c.r / 255.0f), srgb_to_linear(c.g / 255.0f),
            srgb_to_linear(c.b / 255.0f), c.a / 255.0f};
}
inline Color to_srgb(LinearColor c) noexcept {
    const auto byte = [](float v) {
        return static_cast<std::uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f);
    };
    return {byte(linear_to_srgb(c.r)), byte(linear_to_srgb(c.g)), byte(linear_to_srgb(c.b)),
            byte(c.a)};
}

} // namespace tgf
