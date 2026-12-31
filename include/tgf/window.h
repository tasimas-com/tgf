#pragma once
#include "tgf/color.h"
#include "tgf/events.h"
#include "tgf/export.h"

namespace tgf {

enum class Backend { Auto, D3D11, Metal, Cpu, OpenGL };

// The GPU backend of this platform. If it cannot start, TGF uses the CPU and warns.
#ifdef __APPLE__
inline constexpr Backend kGpuBackend = Backend::Metal;
#elif defined(_WIN32)
inline constexpr Backend kGpuBackend = Backend::D3D11;
#else
inline constexpr Backend kGpuBackend = Backend::OpenGL;
#endif

enum class WindowKind {
    Normal,
    Borderless, // no system title bar; still resizes and snaps (see hit_test)
    Popup,      // menus and tooltips: never takes focus
    Child,      // embedded in `parent`, e.g. a plugin editor inside a host
};

// What a point of a borderless window does.
enum class Hit { Client, Caption, MaximizeButton };

class Window;
// Return true to consume the event. The handler may close or destroy windows.
using EventHandler = bool (*)(Window& window, const Event& event, void* user);
using HitTest = Hit (*)(Window& window, int x, int y, void* user);

struct WindowDesc {
    const wchar_t* title = L"TGF";
    int width = 960; // client size in pixels
    int height = 600;
    Color clear_color{30, 30, 30, 255};
    Backend backend = Backend::Auto;
    bool visible = true;

    WindowKind kind = WindowKind::Normal;
    bool use_position = false; // otherwise the system chooses
    int x = 0, y = 0;          // screen pixels; client origin of the parent for Child
    Window* owner = nullptr;   // stays above its owner
    bool modal = false;        // disables `owner` until closed
    void* parent = nullptr;    // HWND, NSView* or X11 window id of the host, for Child
    bool accept_drops = false; // needs platform::init()

    EventHandler on_event = nullptr;
    HitTest hit_test = nullptr; // Borderless only
    void* user = nullptr;
};

// A native window cleared by one render backend. It redraws only when
// invalidated, so an idle window uses no CPU.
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
    // Asks for a redraw on the next pass of the event loop.
    void invalidate() noexcept;
    void set_clear_color(Color color) noexcept;
    // Where the IME candidate list appears (client pixels).
    void set_ime_position(int x, int y) noexcept;
    // Handles pending messages without blocking. Returns false once closed.
    bool poll() noexcept;
    // Blocks until this window is closed.
    void run() noexcept;

    bool is_open() const noexcept;
    float scale() const noexcept;       // 1.0 at 96 DPI
    int refresh_rate() const noexcept;  // Hz of the monitor showing the window, 0 if unknown
    void* native_handle() const noexcept; // HWND, NSView* or X11 window id
    Backend backend() const noexcept;          // the backend actually in use
    const char* backend_name() const noexcept; // e.g. "d3d11-hardware", "d3d11-warp", "cpu"

    struct Impl;

private:
    Impl* impl_ = nullptr;
};

} // namespace tgf
