// The window around TGF's message box (src/dialog). Plain GDI copies the pixels,
// so it keeps working when the graphics device or TGF's renderer is what failed.
#include <mutex>
#include <string>
#include <vector>

#include "core/present.h"
#include "dialog/dialog.h"
#include "platform/win32/win32_common.h"
#include "tgf/platform.h"

namespace tgf {
namespace win32 {
namespace {

constexpr wchar_t kClass[] = L"TgfReport";

struct Saved { // a copy of a report, safe to keep after report() returns
    diag::Code id;
    std::string detail, file;
    int line;
};

std::mutex g_pending_mutex;
std::vector<Saved> g_pending;
thread_local bool t_showing = false;

struct State {
    dialog::Dialog* dialog;
    bool done = false;
};

void act(HWND hwnd, State& state, dialog::Action action) noexcept {
    switch (action) {
    case dialog::Action::Repaint:
        InvalidateRect(hwnd, nullptr, FALSE);
        break;
    case dialog::Action::Copy:
        if (platform::set_clipboard_text(state.dialog->clipboard_text().c_str()))
            state.dialog->mark_copied();
        InvalidateRect(hwnd, nullptr, FALSE);
        break;
    case dialog::Action::Close:
        state.done = true;
        break;
    case dialog::Action::Drag:
        ReleaseCapture();
        SendMessageW(hwnd, WM_NCLBUTTONDOWN, HTCAPTION, 0);
        break;
    case dialog::Action::None:
        break;
    }
}

void paint(HWND hwnd, dialog::Dialog& d) {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = d.width();
    info.bmiHeader.biHeight = -d.height(); // top row first
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    const auto& pixels = d.paint();
    SetDIBitsToDevice(dc, 0, 0, static_cast<DWORD>(d.width()), static_cast<DWORD>(d.height()), 0,
                      0, 0, static_cast<UINT>(d.height()), pixels.data(), &info, DIB_RGB_COLORS);
    EndPaint(hwnd, &ps);
}

LRESULT CALLBACK dialog_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE)
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(
                              reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
    auto* state = reinterpret_cast<State*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!state) return DefWindowProcW(hwnd, msg, wp, lp);
    dialog::Dialog& d = *state->dialog;
    const int x = static_cast<short>(LOWORD(lp)), y = static_cast<short>(HIWORD(lp));
    switch (msg) {
    case WM_PAINT:
        paint(hwnd, d);
        return 0;
    case WM_MOUSEMOVE: {
        TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, hwnd, 0};
        TrackMouseEvent(&track);
        act(hwnd, *state, d.mouse_move(x, y));
        return 0;
    }
    case WM_MOUSELEAVE:
        act(hwnd, *state, d.mouse_move(-1, -1));
        return 0;
    case WM_LBUTTONDOWN:
        SetCapture(hwnd);
        act(hwnd, *state, d.mouse_down(x, y));
        return 0;
    case WM_LBUTTONUP:
        ReleaseCapture();
        act(hwnd, *state, d.mouse_up(x, y));
        return 0;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) act(hwnd, *state, d.key(dialog::Key::Escape));
        if (wp == VK_RETURN) act(hwnd, *state, d.key(dialog::Key::Enter));
        if (wp == VK_SPACE) act(hwnd, *state, d.key(dialog::Key::Space));
        if (wp == VK_TAB) act(hwnd, *state, d.key(dialog::Key::Tab));
        return 0;
    case WM_CLOSE:
        state->done = true;
        return 0;
    default:
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
}

bool run_dialog(const diag::Report& report) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = dialog_proc;
    wc.hInstance = this_module();
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    wc.lpszClassName = kClass;
    if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return false;

    HWND owner = GetActiveWindow();
    HDC screen = GetDC(nullptr);
    const int dpi = GetDeviceCaps(screen, LOGPIXELSY);
    ReleaseDC(nullptr, screen);
    dialog::Dialog d(report, MulDiv(dpi, 100, 96));
    State state{&d};

    HWND hwnd = CreateWindowExW(WS_EX_TOPMOST, kClass, to_wide(d.window_title()).c_str(),
                                WS_POPUP | WS_SYSMENU,
                                (GetSystemMetrics(SM_CXSCREEN) - d.width()) / 2,
                                (GetSystemMetrics(SM_CYSCREEN) - d.height()) / 2, d.width(),
                                d.height(), owner, nullptr, this_module(), &state);
    if (!hwnd) return false;
    if (owner) EnableWindow(owner, FALSE);
    ShowWindow(hwnd, SW_SHOW);
    SetForegroundWindow(hwnd);
    SetFocus(hwnd);
    MSG msg;
    while (!state.done) {
        const BOOL got = GetMessageW(&msg, nullptr, 0, 0);
        if (got <= 0) {
            if (got == 0) PostQuitMessage(static_cast<int>(msg.wParam));
            break;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (owner) EnableWindow(owner, TRUE);
    DestroyWindow(hwnd);
    return true;
}

} // namespace

void show_report(const diag::Report& r) noexcept {
    if (t_showing) return; // a problem inside the dialog is already in the log
    t_showing = true;
    if (!run_dialog(r)) { // last resort: the plain system box
        char full[1000];
        diag::format(r, full, sizeof(full));
        MessageBoxW(nullptr, to_wide(full).c_str(), to_wide(r.entry->title).c_str(),
                    MB_OK | MB_TASKMODAL |
                        (r.entry->severity == diag::Severity::Error ? MB_ICONERROR
                                                                    : MB_ICONWARNING));
    }
    t_showing = false;
}

void show_pending_reports() noexcept {
    std::vector<Saved> pending;
    {
        const std::lock_guard lock(g_pending_mutex);
        pending.swap(g_pending);
    }
    for (const Saved& s : pending)
        show_report({s.id, &diag::describe(s.id), s.detail.c_str(), s.file.c_str(), s.line});
}

} // namespace win32

namespace detail {
void present_dialog(const diag::Report& r) noexcept {
    // Warnings wait for the event loop, so they never interrupt half-done work.
    if (r.entry->severity == diag::Severity::Warning) {
        const std::lock_guard lock(win32::g_pending_mutex);
        win32::g_pending.push_back({r.id, r.detail, r.file, r.line});
    } else {
        win32::show_report(r);
    }
}
} // namespace detail
} // namespace tgf
