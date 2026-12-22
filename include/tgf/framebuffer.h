#pragma once
#include <cstddef>
#include <cstdint>

#include "tgf/color.h"
#include "tgf/export.h"

namespace tgf {

// CPU render target. Memory is reused when the size shrinks or stays the same,
// so a steady-state frame performs no heap allocation.
class TGF_API Framebuffer {
public:
    static constexpr int kMaxSize = 16384;

    Framebuffer() = default;
    ~Framebuffer();
    Framebuffer(const Framebuffer&) = delete;
    Framebuffer& operator=(const Framebuffer&) = delete;

    // Returns false on an invalid size or if allocation fails.
    bool resize(int width, int height) noexcept;
    void clear(Color color) noexcept;

    int width() const noexcept { return width_; }
    int height() const noexcept { return height_; }
    const std::uint32_t* pixels() const noexcept { return pixels_; }

private:
    std::uint32_t* pixels_ = nullptr;
    std::size_t capacity_ = 0;
    int width_ = 0;
    int height_ = 0;
};

} // namespace tgf
