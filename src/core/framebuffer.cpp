#include "tgf/framebuffer.h"

#include <algorithm>
#include <new>

namespace tgf {

Framebuffer::~Framebuffer() { delete[] pixels_; }

bool Framebuffer::resize(int width, int height) noexcept {
    if (width <= 0 || height <= 0 || width > kMaxSize || height > kMaxSize) return false;
    const auto needed = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    if (needed > capacity_) {
        auto* fresh = new (std::nothrow) std::uint32_t[needed];
        if (!fresh) return false;
        delete[] pixels_;
        pixels_ = fresh;
        capacity_ = needed;
    }
    width_ = width;
    height_ = height;
    return true;
}

void Framebuffer::clear(Color color) noexcept {
    if (!pixels_) return;
    std::fill_n(pixels_, static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_),
                pack_bgra(color));
}

} // namespace tgf
