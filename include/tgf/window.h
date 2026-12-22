#pragma once
#include "tgf/color.h"
#include "tgf/export.h"

namespace tgf {

enum class Backend { Auto, D3D11, Cpu };

struct WindowDesc {
    const wchar_t* title = L"TGF";
    int width = 960;   // client size in pixels
    int height = 600;
    Color clear_color{30, 30, 30, 255};
    Backend backend = Backend::Auto;
    bool visible = true;
};

// A native window cleared by one render backend. It redraws only when the
// system invalidates it, so an idle window uses no CPU.
// Create and use it on a single thread.
class TGF_API Window {
public:
    Window() = default;
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    bool create(const WindowDesc& desc) noexcept;
    void destroy() noexcept;

    // Draws and presents one frame now.
    bool render() noexcept;
    // Handles pending messages without blocking. Returns false once closed.
    bool poll() noexcept;
    // Blocks until the window is closed.
    void run() noexcept;

    bool is_open() const noexcept;
    Backend backend() const noexcept;          // the backend actually in use
    const char* backend_name() const noexcept; // e.g. "d3d11-hardware", "d3d11-warp", "cpu"

    struct Impl;

private:
    Impl* impl_ = nullptr;
};

} // namespace tgf
