#include <new>

#include "platform/win32/win32_common.h"
#include "render/renderer.h"
#include "tgf/framebuffer.h"

namespace tgf::detail {
namespace {

class CpuRenderer final : public Renderer {
public:
    explicit CpuRenderer(HWND hwnd) noexcept : hwnd_(hwnd) {}

    bool resize(int width, int height) noexcept override { return fb_.resize(width, height); }

    bool clear_and_present(Color color) noexcept override {
        if (!fb_.pixels()) return false;
        fb_.clear(color);

        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(info.bmiHeader);
        info.bmiHeader.biWidth = fb_.width();
        info.bmiHeader.biHeight = -fb_.height(); // top-down rows
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;

        HDC dc = GetDC(hwnd_);
        if (!dc) return false;
        const int lines = SetDIBitsToDevice(
            dc, 0, 0, static_cast<DWORD>(fb_.width()), static_cast<DWORD>(fb_.height()), 0, 0, 0,
            static_cast<UINT>(fb_.height()), fb_.pixels(), &info, DIB_RGB_COLORS);
        ReleaseDC(hwnd_, dc);
        return lines != 0;
    }

    Backend backend() const noexcept override { return Backend::Cpu; }
    const char* name() const noexcept override { return "cpu"; }

private:
    HWND hwnd_;
    Framebuffer fb_;
};

} // namespace

Renderer* create_cpu_renderer(void* target) noexcept {
    return new (std::nothrow) CpuRenderer(static_cast<HWND>(target));
}

} // namespace tgf::detail
