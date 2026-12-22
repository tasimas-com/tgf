#include <new>

#include "render/renderer.h"

namespace tgf {

struct Window::Impl {
    HWND hwnd = nullptr;
    detail::Renderer* renderer = nullptr;
    Color clear_color{};

    bool draw() noexcept { return renderer && renderer->clear_and_present(clear_color); }
};

namespace {

constexpr wchar_t kClassName[] = L"TgfWindow";

// The module that contains this code: the DLL or the executable.
HINSTANCE this_module() noexcept {
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                           GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&this_module), &module);
    return module;
}

LRESULT CALLBACK window_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lp);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA,
                          reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    }
    auto* impl = reinterpret_cast<Window::Impl*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!impl) return DefWindowProcW(hwnd, msg, wp, lp);

    switch (msg) {
    case WM_ERASEBKGND:
        return 1; // the renderer paints every pixel; this avoids flicker
    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(hwnd, &ps);
        impl->draw();
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_SIZE:
        if (impl->renderer && wp != SIZE_MINIMIZED) {
            impl->renderer->resize(LOWORD(lp), HIWORD(lp));
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_DPICHANGED: {
        const auto* r = reinterpret_cast<const RECT*>(lp);
        SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_NCDESTROY:
        impl->hwnd = nullptr;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        break;
    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

bool register_class() noexcept {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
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
    if (desc.width <= 0 || desc.height <= 0 || !register_class()) return false;

    impl_ = new (std::nothrow) Impl;
    if (!impl_) return false;
    impl_->clear_color = desc.clear_color;

    RECT rect{0, 0, desc.width, desc.height};
    AdjustWindowRect(&rect, WS_OVERLAPPEDWINDOW, FALSE);
    impl_->hwnd = CreateWindowExW(0, kClassName, desc.title, WS_OVERLAPPEDWINDOW, CW_USEDEFAULT,
                                  CW_USEDEFAULT, rect.right - rect.left, rect.bottom - rect.top,
                                  nullptr, nullptr, this_module(), impl_);
    if (!impl_->hwnd) {
        destroy();
        return false;
    }

    if (desc.backend != Backend::Cpu)
        impl_->renderer = detail::create_d3d11_renderer(impl_->hwnd);
    // Auto falls back to the CPU. An explicit D3D11 request fails instead.
    if (!impl_->renderer && desc.backend != Backend::D3D11)
        impl_->renderer = detail::create_cpu_renderer(impl_->hwnd);

    RECT client{};
    GetClientRect(impl_->hwnd, &client);
    if (!impl_->renderer || !impl_->renderer->resize(client.right, client.bottom)) {
        destroy();
        return false;
    }

    if (desc.visible) {
        ShowWindow(impl_->hwnd, SW_SHOW);
        UpdateWindow(impl_->hwnd);
    }
    return true;
}

void Window::destroy() noexcept {
    if (!impl_) return;
    delete impl_->renderer; // release the swapchain before its window
    impl_->renderer = nullptr;
    if (impl_->hwnd) DestroyWindow(impl_->hwnd);
    delete impl_;
    impl_ = nullptr;
}

bool Window::render() noexcept { return is_open() && impl_->draw(); }

bool Window::poll() noexcept {
    MSG msg;
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return is_open();
}

void Window::run() noexcept {
    MSG msg;
    // GetMessage sleeps until there is work: 0% CPU while idle.
    while (is_open() && GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
}

bool Window::is_open() const noexcept { return impl_ && impl_->hwnd; }

Backend Window::backend() const noexcept {
    return impl_ && impl_->renderer ? impl_->renderer->backend() : Backend::Auto;
}

const char* Window::backend_name() const noexcept {
    return impl_ && impl_->renderer ? impl_->renderer->name() : "none";
}

} // namespace tgf
