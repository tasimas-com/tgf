#include <cstring>
#include <new>

#include "platform/win32/win32_common.h"

#include <imm.h>
#include <windowsx.h>

#include "render/renderer.h"
#include "tgf/platform.h"

namespace tgf {

struct Window::Impl {
    Window* self = nullptr;
    HWND hwnd = nullptr;
    HWND modal_owner = nullptr; // re-enabled when this window closes
    detail::Renderer* renderer = nullptr;
    void* drop_target = nullptr;
    EventHandler handler = nullptr;
    HitTest hit_test = nullptr;
    void* user = nullptr;
    Color clear_color{};
    WindowKind kind = WindowKind::Normal;
    int depth = 0;    // nested window_proc and handler calls
    bool dead = false; // destroy() was called while depth > 0
    bool tracking_mouse = false;
    unsigned buttons = 0; // held mouse buttons, for capture
    wchar_t high_surrogate = 0;

    bool draw() noexcept {
        if (!renderer) return false;
        if (renderer->clear_and_present(clear_color)) return true;
        if (renderer->backend() != Backend::Cpu) {
            // Repair: the graphics device is gone, keep the window alive on the CPU.
            delete renderer;
            renderer = detail::create_cpu_renderer(hwnd);
            RECT client{};
            GetClientRect(hwnd, &client);
            if (renderer && renderer->resize(client.right, client.bottom) &&
                renderer->clear_and_present(clear_color)) {
                TGF_REPORT(GpuLost, "switched to the CPU renderer");
                return true;
            }
        }
        if (IsWindowVisible(hwnd) && !IsIconic(hwnd))
            TGF_REPORT(FrameNotShown, "renderer %s", renderer ? renderer->name() : "none");
        return false;
    }
    void enter() noexcept { ++depth; }
    void leave() noexcept {
        if (--depth == 0 && dead) delete this;
    }
};

namespace win32 {

bool emit(Window::Impl& impl, const Event& event) noexcept {
    if (!impl.handler || impl.dead) return false;
    impl.enter();
    bool consumed = false;
    try {
        consumed = impl.handler(*impl.self, event, impl.user);
    } catch (...) { // an exception must never cross the window procedure
        TGF_REPORT(CallbackThrew, "while handling %s", event_name(event.type));
    }
    impl.leave();
    return consumed;
}

} // namespace win32

namespace {

using win32::emit;
using win32::this_module;

constexpr wchar_t kClassName[] = L"TgfWindow";

std::uint8_t modifiers() noexcept {
    const auto down = [](int key) { return (GetKeyState(key) & 0x8000) != 0; };
    std::uint8_t mods = 0;
    if (down(VK_SHIFT)) mods |= ModShift;
    if (down(VK_CONTROL)) mods |= ModCtrl;
    if (down(VK_MENU)) mods |= ModAlt;
    if (down(VK_LWIN) || down(VK_RWIN)) mods |= ModSuper;
    return mods;
}

Event make_event(EventType type) noexcept {
    Event event;
    event.type = type;
    event.mods = modifiers();
    return event;
}

void emit_mouse(Window::Impl& impl, EventType type, MouseButton button, LPARAM lp) noexcept {
    Event event = make_event(type);
    event.button = button;
    event.x = GET_X_LPARAM(lp);
    event.y = GET_Y_LPARAM(lp);
    emit(impl, event);
}

void mouse_button(Window::Impl& impl, HWND hwnd, MouseButton button, bool down,
                  LPARAM lp) noexcept {
    const unsigned bit = 1u << static_cast<unsigned>(button);
    if (down) {
        // Keep receiving moves while a button is held, even outside the window.
        if (!impl.buttons) SetCapture(hwnd);
        impl.buttons |= bit;
    } else {
        impl.buttons &= ~bit;
        if (!impl.buttons && GetCapture() == hwnd) ReleaseCapture();
    }
    emit_mouse(impl, down ? EventType::MouseDown : EventType::MouseUp, button, lp);
}

// Returns true for touch and pen, which must not also act as a mouse.
bool pointer_message(Window::Impl& impl, HWND hwnd, EventType type, WPARAM wp) noexcept {
    const UINT32 id = GET_POINTERID_WPARAM(wp);
    POINTER_INPUT_TYPE input = PT_POINTER;
    if (!GetPointerType(id, &input) || (input != PT_TOUCH && input != PT_PEN)) return false;

    Event event = make_event(type);
    event.pointer_id = id;
    POINTER_INFO info{};
    if (input == PT_PEN) {
        POINTER_PEN_INFO pen{};
        if (!GetPointerPenInfo(id, &pen)) return false;
        info = pen.pointerInfo;
        event.pointer = PointerType::Pen;
        event.pressure = static_cast<float>(pen.pressure) / 1024.0f;
        event.tilt_x = static_cast<float>(pen.tiltX);
        event.tilt_y = static_cast<float>(pen.tiltY);
    } else {
        POINTER_TOUCH_INFO touch{};
        if (!GetPointerTouchInfo(id, &touch)) return false;
        info = touch.pointerInfo;
        event.pointer = PointerType::Touch;
        event.pressure = static_cast<float>(touch.pressure) / 1024.0f;
    }
    POINT p = info.ptPixelLocation;
    ScreenToClient(hwnd, &p);
    event.x = p.x;
    event.y = p.y;
    emit(impl, event);
    return true;
}

std::string composition_string(HIMC context, DWORD which) noexcept {
    const LONG bytes = ImmGetCompositionStringW(context, which, nullptr, 0);
    if (bytes <= 0) return {};
    std::wstring wide(static_cast<std::size_t>(bytes) / sizeof(wchar_t), L'\0');
    ImmGetCompositionStringW(context, which, wide.data(), static_cast<DWORD>(bytes));
    return win32::to_utf8(wide.c_str(), static_cast<int>(wide.size()));
}

void ime_composition(Window::Impl& impl, HWND hwnd, LPARAM lp) noexcept {
    HIMC context = ImmGetContext(hwnd);
    if (!context) return;
    std::string result, pending;
    int cursor = 0;
    if (lp & GCS_RESULTSTR) result = composition_string(context, GCS_RESULTSTR);
    if (lp & GCS_COMPSTR) {
        pending = composition_string(context, GCS_COMPSTR);
        cursor = static_cast<int>(ImmGetCompositionStringW(context, GCS_CURSORPOS, nullptr, 0));
    }
    ImmReleaseContext(hwnd, context);

    if (!result.empty()) {
        Event event = make_event(EventType::Text);
        event.text = result.c_str();
        emit(impl, event);
    }
    if (lp & GCS_COMPSTR) {
        Event event = make_event(EventType::ImeComposition);
        event.text = pending.c_str();
        event.ime_cursor = cursor; // in UTF-16 units
        emit(impl, event);
    }
}

void character(Window::Impl& impl, wchar_t unit) noexcept {
    if (IS_HIGH_SURROGATE(unit)) {
        impl.high_surrogate = unit;
        return;
    }
    wchar_t units[2] = {unit, 0};
    int length = 1;
    if (IS_LOW_SURROGATE(unit)) {
        if (!impl.high_surrogate) return;
        units[0] = impl.high_surrogate;
        units[1] = unit;
        length = 2;
    }
    impl.high_surrogate = 0;
    // Control characters (Enter, Backspace, Ctrl+letter) arrive as keys instead.
    if (length == 1 && (unit < 32 || unit == 127)) return;
    const std::string utf8 = win32::to_utf8(units, length);
    Event event = make_event(EventType::Text);
    event.text = utf8.c_str();
    emit(impl, event);
}

LRESULT hit_borderless(Window::Impl& impl, HWND hwnd, LPARAM lp) noexcept {
    POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    ScreenToClient(hwnd, &p);
    RECT client{};
    GetClientRect(hwnd, &client);
    if (!IsZoomed(hwnd)) {
        const int border = MulDiv(6, static_cast<int>(GetDpiForWindow(hwnd)), 96);
        const bool left = p.x < border, right = p.x >= client.right - border;
        const bool top = p.y < border, bottom = p.y >= client.bottom - border;
        if (top && left) return HTTOPLEFT;
        if (top && right) return HTTOPRIGHT;
        if (bottom && left) return HTBOTTOMLEFT;
        if (bottom && right) return HTBOTTOMRIGHT;
        if (left) return HTLEFT;
        if (right) return HTRIGHT;
        if (top) return HTTOP;
        if (bottom) return HTBOTTOM;
    }
    if (!impl.hit_test || impl.dead) return HTCLIENT;
    switch (impl.hit_test(*impl.self, p.x, p.y, impl.user)) {
    case Hit::Caption: return HTCAPTION;
    case Hit::MaximizeButton: return HTMAXBUTTON; // shows the Windows 11 snap menu
    case Hit::Client: break;
    }
    return HTCLIENT;
}

void restore_owner(Window::Impl& impl) noexcept {
    if (!impl.modal_owner) return;
    EnableWindow(impl.modal_owner, TRUE);
    SetActiveWindow(impl.modal_owner);
    impl.modal_owner = nullptr;
}

LRESULT handle(Window::Impl& impl, HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) noexcept {
    switch (msg) {
    case WM_ERASEBKGND:
        return 1; // the renderer paints every pixel; this avoids flicker
    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(hwnd, &ps);
        impl.draw();
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_SIZE:
        if (impl.renderer && wp != SIZE_MINIMIZED) {
            impl.renderer->resize(LOWORD(lp), HIWORD(lp));
            InvalidateRect(hwnd, nullptr, FALSE);
            Event event = make_event(EventType::Resized);
            event.width = LOWORD(lp);
            event.height = HIWORD(lp);
            emit(impl, event);
        }
        return 0;
    case WM_MOVE: {
        Event event = make_event(EventType::Moved);
        event.x = GET_X_LPARAM(lp);
        event.y = GET_Y_LPARAM(lp);
        emit(impl, event);
        return 0;
    }
    case WM_DPICHANGED: {
        const auto* r = reinterpret_cast<const RECT*>(lp);
        SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        Event event = make_event(EventType::DpiChanged);
        event.scale = static_cast<float>(HIWORD(wp)) / 96.0f;
        emit(impl, event);
        return 0;
    }
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
        impl.high_surrogate = 0;
        emit(impl,
             make_event(msg == WM_SETFOCUS ? EventType::FocusGained : EventType::FocusLost));
        return 0;
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
    case WM_KEYUP:
    case WM_SYSKEYUP: {
        const bool down = msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN;
        Event event = make_event(down ? EventType::KeyDown : EventType::KeyUp);
        event.key = static_cast<int>(wp);
        event.scancode = static_cast<int>((lp >> 16) & 0x1FF);
        event.repeat = down && (lp & (1 << 30)) != 0;
        const bool consumed = emit(impl, event);
        // Keep system shortcuts such as Alt+F4 unless the app consumed the key.
        if (consumed || msg == WM_KEYDOWN || msg == WM_KEYUP) return 0;
        break;
    }
    case WM_CHAR:
        character(impl, static_cast<wchar_t>(wp));
        return 0;
    case WM_IME_STARTCOMPOSITION:
        return 0; // TGF draws the composition text itself
    case WM_IME_COMPOSITION:
        ime_composition(impl, hwnd, lp);
        return 0;
    case WM_IME_ENDCOMPOSITION:
        emit(impl, make_event(EventType::ImeEnd));
        break;
    case WM_INPUTLANGCHANGE:
        emit(impl, make_event(EventType::InputLanguageChanged));
        break;
    case WM_MOUSEMOVE:
        if (!impl.tracking_mouse) {
            TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, hwnd, 0};
            impl.tracking_mouse = TrackMouseEvent(&track) != 0;
        }
        emit_mouse(impl, EventType::MouseMove, MouseButton::None, lp);
        return 0;
    case WM_MOUSELEAVE:
        impl.tracking_mouse = false;
        emit(impl, make_event(EventType::MouseLeave));
        return 0;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK: mouse_button(impl, hwnd, MouseButton::Left, true, lp); return 0;
    case WM_LBUTTONUP: mouse_button(impl, hwnd, MouseButton::Left, false, lp); return 0;
    case WM_RBUTTONDOWN: mouse_button(impl, hwnd, MouseButton::Right, true, lp); return 0;
    case WM_RBUTTONUP: mouse_button(impl, hwnd, MouseButton::Right, false, lp); return 0;
    case WM_MBUTTONDOWN: mouse_button(impl, hwnd, MouseButton::Middle, true, lp); return 0;
    case WM_MBUTTONUP: mouse_button(impl, hwnd, MouseButton::Middle, false, lp); return 0;
    case WM_XBUTTONDOWN:
    case WM_XBUTTONUP:
        mouse_button(impl, hwnd,
                     GET_XBUTTON_WPARAM(wp) == XBUTTON1 ? MouseButton::X1 : MouseButton::X2,
                     msg == WM_XBUTTONDOWN, lp);
        return TRUE;
    case WM_CAPTURECHANGED:
        impl.buttons = 0;
        return 0;
    case WM_MOUSEWHEEL:
    case WM_MOUSEHWHEEL: {
        Event event = make_event(EventType::Wheel);
        POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        ScreenToClient(hwnd, &p);
        event.x = p.x;
        event.y = p.y;
        const float notches = static_cast<float>(GET_WHEEL_DELTA_WPARAM(wp)) / WHEEL_DELTA;
        (msg == WM_MOUSEWHEEL ? event.wheel_y : event.wheel_x) = notches;
        emit(impl, event);
        return 0;
    }
    case WM_POINTERDOWN:
        if (pointer_message(impl, hwnd, EventType::PointerDown, wp)) return 0;
        break;
    case WM_POINTERUPDATE:
        if (pointer_message(impl, hwnd, EventType::PointerMove, wp)) return 0;
        break;
    case WM_POINTERUP:
        if (pointer_message(impl, hwnd, EventType::PointerUp, wp)) return 0;
        break;
    case WM_MOUSEACTIVATE:
        if (impl.kind == WindowKind::Popup) return MA_NOACTIVATE;
        break;
    case WM_NCCALCSIZE:
        if (impl.kind == WindowKind::Borderless && wp) {
            if (IsZoomed(hwnd)) { // keep a maximized window inside the work area
                MONITORINFO info{};
                info.cbSize = sizeof(info);
                if (GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &info))
                    reinterpret_cast<NCCALCSIZE_PARAMS*>(lp)->rgrc[0] = info.rcWork;
            }
            return 0; // the client area covers the whole window
        }
        break;
    case WM_NCHITTEST:
        if (impl.kind == WindowKind::Borderless) return hit_borderless(impl, hwnd, lp);
        break;
    case WM_NCLBUTTONDOWN:
        // Stop DefWindowProc from drawing the classic maximize button.
        if (impl.kind == WindowKind::Borderless && wp == HTMAXBUTTON) return 0;
        break;
    case WM_NCLBUTTONUP:
        if (impl.kind == WindowKind::Borderless && wp == HTMAXBUTTON) {
            ShowWindow(hwnd, IsZoomed(hwnd) ? SW_RESTORE : SW_MAXIMIZE);
            return 0;
        }
        break;
    case WM_CLOSE:
        if (!emit(impl, make_event(EventType::CloseRequested)) && impl.hwnd && !impl.dead) {
            restore_owner(impl); // before destroying, so focus returns to it
            DestroyWindow(hwnd);
        }
        return 0;
    case WM_DESTROY:
        restore_owner(impl);
        win32::revoke_drop_target(hwnd, impl.drop_target);
        impl.drop_target = nullptr;
        return 0;
    case WM_NCDESTROY:
        impl.hwnd = nullptr;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        break;
    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT CALLBACK window_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lp);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA,
                          reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    }
    auto* impl = reinterpret_cast<Window::Impl*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!impl) return DefWindowProcW(hwnd, msg, wp, lp);
    impl->enter();
    const LRESULT result = handle(*impl, hwnd, msg, wp, lp);
    impl->leave();
    return result;
}

bool register_class() noexcept {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = window_proc;
    wc.hInstance = this_module();
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)); // IDC_ARROW
    wc.lpszClassName = kClassName;
    return RegisterClassExW(&wc) != 0 || GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
}

} // namespace

Window::~Window() { destroy(); }

bool Window::create(const WindowDesc& desc) noexcept {
    destroy();
    if (!register_class()) {
        TGF_REPORT(WindowCreationFailed, "%s", win32::system_error(GetLastError()).c_str());
        return false;
    }
    const auto parent = static_cast<HWND>(desc.parent);
    const bool child = desc.kind == WindowKind::Child;
    if (child && !IsWindow(parent)) {
        TGF_REPORT(HostWindowMissing, "parent handle %p", desc.parent);
        return false;
    }

    // Repair impossible sizes instead of failing.
    int width = desc.width, height = desc.height;
    if (width <= 0 || width > 16384) width = width <= 0 ? 640 : 16384;
    if (height <= 0 || height > 16384) height = height <= 0 ? 480 : 16384;
    if (width != desc.width || height != desc.height)
        TGF_REPORT(WindowSizeAdjusted, "asked %dx%d, using %dx%d", desc.width, desc.height, width,
                   height);

    const HWND owner =
        desc.owner ? static_cast<HWND>(desc.owner->native_handle()) : nullptr;
    const bool modal = desc.modal && owner;
    if (desc.modal && !owner) TGF_REPORT(ModalWithoutOwner, "no open owner");

    Impl* impl = new (std::nothrow) Impl;
    if (!impl) {
        TGF_REPORT(OutOfMemory, "window state");
        return false;
    }
    impl->self = this;
    impl->clear_color = desc.clear_color;
    impl->kind = desc.kind;
    impl->user = desc.user;
    impl_ = impl;

    DWORD style = WS_OVERLAPPEDWINDOW, ex_style = 0;
    if (desc.kind == WindowKind::Popup) {
        style = WS_POPUP;
        ex_style = WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
    } else if (child) {
        style = WS_CHILD | WS_CLIPSIBLINGS;
    }

    RECT rect{0, 0, width, height};
    if (desc.kind == WindowKind::Normal) {
        const HWND reference = owner ? owner : GetDesktopWindow();
        AdjustWindowRectExForDpi(&rect, style, FALSE, ex_style, GetDpiForWindow(reference));
    }
    const int x = desc.use_position || child ? desc.x : CW_USEDEFAULT;
    const int y = desc.use_position || child ? desc.y : CW_USEDEFAULT;
    DWORD error = 0;
    for (int attempt = 0; attempt < 2 && !impl->hwnd; ++attempt) {
        if (attempt) Sleep(50); // a transient shortage often clears
        impl->hwnd = CreateWindowExW(ex_style, kClassName, desc.title, style, x, y,
                                     rect.right - rect.left, rect.bottom - rect.top,
                                     child ? parent : owner, nullptr, this_module(), impl);
        if (!impl->hwnd) error = GetLastError();
    }
    if (!impl->hwnd) {
        destroy();
        TGF_REPORT(WindowCreationFailed, "%s", win32::system_error(error).c_str());
        return false;
    }
    if (desc.kind == WindowKind::Borderless) // apply WM_NCCALCSIZE now
        SetWindowPos(impl->hwnd, nullptr, 0, 0, 0, 0,
                     SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);

    RECT client{};
    GetClientRect(impl->hwnd, &client);
    const auto start = [&](detail::Renderer* renderer) {
        if (renderer && !renderer->resize(client.right, client.bottom)) {
            delete renderer;
            renderer = nullptr;
        }
        return renderer;
    };
    if (desc.backend != Backend::Cpu) {
        impl->renderer = start(detail::create_gpu_renderer(impl->hwnd));
        if (!impl->renderer) impl->renderer = start(detail::create_gpu_renderer(impl->hwnd));
    }
    const bool gpu_wanted = desc.backend != Backend::Cpu;
    const bool gpu_failed = gpu_wanted && !impl->renderer;
    if (!impl->renderer) impl->renderer = start(detail::create_cpu_renderer(impl->hwnd));
    if (!impl->renderer) {
        destroy();
        TGF_REPORT(NoRenderer, "client area %ldx%ld", client.right, client.bottom);
        return false;
    }
    if (gpu_failed) TGF_REPORT(GpuUnavailable, "Direct3D 11 did not start");
    if (std::strcmp(impl->renderer->name(), "d3d11-warp") == 0)
        TGF_REPORT(SoftwareGpu, "Windows software adapter (WARP)");

    if (desc.accept_drops)
    {
        impl->drop_target = win32::register_drop_target(impl->hwnd, *impl);
        if (!impl->drop_target) TGF_REPORT(DropUnavailable, "was platform::init() called?");
    }
    // Events start only once the window is fully built.
    impl->hit_test = desc.hit_test;
    impl->handler = desc.on_event;
    if (modal) {
        impl->modal_owner = owner;
        EnableWindow(owner, FALSE);
    }

    if (desc.visible) {
        const int show = desc.kind == WindowKind::Popup ? SW_SHOWNOACTIVATE : SW_SHOW;
        ShowWindow(impl->hwnd, show); // may run the handler, which may destroy us
        if (impl_ == impl && impl->hwnd) UpdateWindow(impl->hwnd);
    }
    return true;
}

void Window::destroy() noexcept {
    Impl* impl = impl_;
    if (!impl) return;
    impl_ = nullptr;
    impl->handler = nullptr;
    impl->hit_test = nullptr;
    impl->enter(); // keep impl alive through the teardown messages
    impl->dead = true;
    restore_owner(*impl);
    delete impl->renderer; // release the swapchain before its window
    impl->renderer = nullptr;
    if (impl->hwnd) DestroyWindow(impl->hwnd);
    impl->leave(); // deletes now, or when the outermost call returns
}

bool Window::render() noexcept { return is_open() && impl_->draw(); }

void Window::invalidate() noexcept {
    if (is_open()) InvalidateRect(impl_->hwnd, nullptr, FALSE);
}

void Window::set_clear_color(Color color) noexcept {
    if (!impl_) return;
    impl_->clear_color = color;
    invalidate();
}

void Window::set_ime_position(int x, int y) noexcept {
    if (!is_open()) return;
    if (HIMC context = ImmGetContext(impl_->hwnd)) {
        CANDIDATEFORM form{};
        form.dwStyle = CFS_CANDIDATEPOS;
        form.ptCurrentPos = {x, y};
        ImmSetCandidateWindow(context, &form);
        ImmReleaseContext(impl_->hwnd, context);
    }
}

bool Window::poll() noexcept {
    platform::poll();
    return is_open();
}

void Window::run() noexcept {
    // wait() sleeps until there is work: 0% CPU while idle.
    while (is_open() && platform::wait(-1)) {
    }
}

bool Window::is_open() const noexcept { return impl_ && impl_->hwnd; }

float Window::scale() const noexcept {
    return is_open() ? static_cast<float>(GetDpiForWindow(impl_->hwnd)) / 96.0f : 1.0f;
}

int Window::refresh_rate() const noexcept {
    if (!is_open()) return 0;
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(MonitorFromWindow(impl_->hwnd, MONITOR_DEFAULTTONEAREST), &info))
        return 0;
    DEVMODEW mode{};
    mode.dmSize = sizeof(mode);
    if (!EnumDisplaySettingsW(info.szDevice, ENUM_CURRENT_SETTINGS, &mode)) return 0;
    return mode.dmDisplayFrequency > 1 ? static_cast<int>(mode.dmDisplayFrequency) : 0;
}

void* Window::native_handle() const noexcept { return impl_ ? impl_->hwnd : nullptr; }

Backend Window::backend() const noexcept {
    return impl_ && impl_->renderer ? impl_->renderer->backend() : Backend::Auto;
}

const char* Window::backend_name() const noexcept {
    return impl_ && impl_->renderer ? impl_->renderer->name() : "none";
}

} // namespace tgf
