#include <new>
#include <vector>

#include "platform/x11/x11_common.h"
#include "render/renderer.h"
#include "tgf/framebuffer.h"

namespace tgf::detail {
namespace {

class CpuRenderer final : public Renderer {
public:
    explicit CpuRenderer(const x11::NativeTarget& target) noexcept
        : t_(target), gc_(XCreateGC(target.dpy, target.window, 0, nullptr)) {}
    ~CpuRenderer() override {
        if (gc_) XFreeGC(t_.dpy, gc_);
    }

    bool resize(int width, int height) noexcept override { return fb_.resize(width, height); }

    bool clear_and_present(Color color) noexcept override {
        if (!fb_.pixels() || !gc_) return false;
        fb_.clear(color);
        const int w = fb_.width(), h = fb_.height();
        XImage* image = XCreateImage(t_.dpy, t_.visual, static_cast<unsigned>(t_.depth), ZPixmap, 0,
                                     nullptr, static_cast<unsigned>(w), static_cast<unsigned>(h),
                                     32, 0);
        if (!image) return false;
        // The usual screen layout is the framebuffer's own. Others (16-bit
        // screens on old computers) are converted.
        const bool direct = image->bits_per_pixel == 32 && image->byte_order == LSBFirst &&
                            t_.visual->red_mask == 0xFF0000 && t_.visual->blue_mask == 0xFF;
        if (direct) {
            image->data = const_cast<char*>(reinterpret_cast<const char*>(fb_.pixels()));
            image->bytes_per_line = w * 4;
        } else {
            converted_.resize(static_cast<std::size_t>(image->bytes_per_line) *
                              static_cast<std::size_t>(h));
            image->data = converted_.data();
            const auto channel = [](unsigned value, unsigned long mask) {
                if (!mask) return 0ul;
                const int shift = __builtin_ctzl(mask);
                return (value * (mask >> shift) / 255) << shift;
            };
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x) {
                    const std::uint32_t p = fb_.pixels()[y * w + x];
                    XPutPixel(image, x, y,
                              channel((p >> 16) & 255, t_.visual->red_mask) |
                                  channel((p >> 8) & 255, t_.visual->green_mask) |
                                  channel(p & 255, t_.visual->blue_mask));
                }
        }
        XPutImage(t_.dpy, t_.window, gc_, image, 0, 0, 0, 0, static_cast<unsigned>(w),
                  static_cast<unsigned>(h));
        image->data = nullptr; // not Xlib's to free
        XDestroyImage(image);
        XFlush(t_.dpy);
        return true;
    }

    Backend backend() const noexcept override { return Backend::Cpu; }
    const char* name() const noexcept override { return "cpu"; }

private:
    x11::NativeTarget t_;
    GC gc_;
    Framebuffer fb_;
    std::vector<char> converted_;
};

} // namespace

Renderer* create_cpu_renderer(void* target) noexcept {
    return new (std::nothrow) CpuRenderer(*static_cast<x11::NativeTarget*>(target));
}

} // namespace tgf::detail
