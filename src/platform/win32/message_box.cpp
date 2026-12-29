// TGF's own error dialog. It draws with GDI on purpose: it must keep working
// when the graphics device or TGF's renderer is what failed.
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

#include "core/present.h"
#include "platform/win32/win32_common.h"
#include "tgf/platform.h"

namespace tgf {
namespace win32 {
namespace {

constexpr wchar_t kClass[] = L"TgfReport";
constexpr int kWidth = 560, kPad = 24, kButtonW = 130, kButtonH = 34;
constexpr int kCopy = 100, kClose = IDCANCEL;

struct Dialog {
    std::wstring title, cause, solution, code, clipboard;
    bool error = true;
    bool done = false;
    int dpi = 96;
    HFONT bold = nullptr, normal = nullptr;
    int s(int v) const noexcept { return MulDiv(v, dpi, 96); }
};

struct Saved { // a copy of a report, safe to keep after report() returns
    diag::Code id;
    std::string detail, file;
    int line;
};

std::mutex g_pending_mutex;
std::vector<Saved> g_pending;
thread_local bool t_showing = false;

int text_block(HDC dc, const Dialog& d, HFONT font, const std::wstring& text, int y,
               COLORREF color, bool draw) noexcept {
    SelectObject(dc, font);
    SetTextColor(dc, color);
    RECT r{d.s(kPad), y, d.s(kWidth - kPad), y};
    DrawTextW(dc, text.c_str(), -1, &r, DT_WORDBREAK | DT_NOPREFIX | DT_CALCRECT);
    r.right = d.s(kWidth - kPad);
    if (draw) DrawTextW(dc, text.c_str(), -1, &r, DT_WORDBREAK | DT_NOPREFIX);
    return r.bottom;
}

// Returns the height of the content; draws it when `draw` is true.
int layout(HDC dc, const Dialog& d, bool draw) noexcept {
    const COLORREF white = RGB(240, 240, 240), grey = RGB(170, 170, 170);
    const COLORREF accent = d.error ? RGB(255, 107, 107) : RGB(255, 190, 80);
    SetBkMode(dc, TRANSPARENT);
    int y = d.s(kPad);
    y = text_block(dc, d, d.bold, d.title, y, accent, draw) + d.s(14);
    y = text_block(dc, d, d.bold, L"What happened", y, grey, draw) + d.s(2);
    y = text_block(dc, d, d.normal, d.cause, y, white, draw) + d.s(12);
    y = text_block(dc, d, d.bold, L"What you can do", y, grey, draw) + d.s(2);
    y = text_block(dc, d, d.normal, d.solution, y, white, draw) + d.s(12);
    y = text_block(dc, d, d.normal, d.code, y, grey, draw);
    return y + d.s(20);
}

void copy_details(const Dialog& d) noexcept {
    platform::set_clipboard_text(to_utf8(d.clipboard.c_str()).c_str());
}

LRESULT CALLBACK dialog_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE)
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(
                              reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
    auto* d = reinterpret_cast<Dialog*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!d) return DefWindowProcW(hwnd, msg, wp, lp);
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT client;
        GetClientRect(hwnd, &client);
        SetDCBrushColor(dc, RGB(37, 37, 38));
        FillRect(dc, &client, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        layout(dc, *d, true);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(wp) == kCopy) copy_details(*d);
        if (LOWORD(wp) == kClose || LOWORD(wp) == IDOK) d->done = true;
        return 0;
    case WM_CLOSE:
        d->done = true;
        return 0;
    default:
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
}

bool run_dialog(Dialog& d) noexcept {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = dialog_proc;
    wc.hInstance = this_module();
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    wc.lpszClassName = kClass;
    if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return false;

    HWND owner = GetActiveWindow();
    HDC screen = GetDC(nullptr);
    d.dpi = GetDeviceCaps(screen, LOGPIXELSY);
    d.bold = CreateFontW(-d.s(15), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                         CLEARTYPE_QUALITY, 0, L"Segoe UI");
    d.normal = CreateFontW(-d.s(14), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                           CLEARTYPE_QUALITY, 0, L"Segoe UI");
    HDC memory = CreateCompatibleDC(screen);
    const int content = layout(memory, d, false);
    DeleteDC(memory);
    ReleaseDC(nullptr, screen);

    const DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    RECT rect{0, 0, d.s(kWidth), content + d.s(kButtonH + kPad)};
    AdjustWindowRectEx(&rect, style, FALSE, 0);
    const int w = rect.right - rect.left, h = rect.bottom - rect.top;
    HWND hwnd = CreateWindowExW(WS_EX_TOPMOST, kClass,
                                d.error ? L"Something went wrong" : L"Warning", style,
                                (GetSystemMetrics(SM_CXSCREEN) - w) / 2,
                                (GetSystemMetrics(SM_CYSCREEN) - h) / 2, w, h, owner, nullptr,
                                this_module(), &d);
    if (hwnd) {
        const auto button = [&](const wchar_t* label, int id, int x, DWORD kind) {
            HWND b = CreateWindowExW(0, L"BUTTON", label, WS_CHILD | WS_VISIBLE | WS_TABSTOP | kind,
                                     x, content, d.s(kButtonW), d.s(kButtonH), hwnd,
                                     reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                                     this_module(), nullptr);
            SendMessageW(b, WM_SETFONT, reinterpret_cast<WPARAM>(d.normal), TRUE);
            return b;
        };
        button(L"Copy details", kCopy, d.s(kWidth - kPad - 2 * kButtonW - 10), BS_PUSHBUTTON);
        HWND close = button(L"Close", kClose, d.s(kWidth - kPad - kButtonW), BS_DEFPUSHBUTTON);
        if (owner) EnableWindow(owner, FALSE);
        ShowWindow(hwnd, SW_SHOW);
        SetForegroundWindow(hwnd);
        SetFocus(close);
        MSG msg;
        while (!d.done) {
            const BOOL got = GetMessageW(&msg, nullptr, 0, 0);
            if (got <= 0) {
                if (got == 0) PostQuitMessage(static_cast<int>(msg.wParam));
                break;
            }
            if (!IsDialogMessageW(hwnd, &msg)) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }
        if (owner) EnableWindow(owner, TRUE);
        DestroyWindow(hwnd);
    }
    DeleteObject(d.bold);
    DeleteObject(d.normal);
    return hwnd != nullptr;
}

} // namespace

void show_report(const diag::Report& r) noexcept {
    if (t_showing) return; // a problem inside the dialog is already in the log
    t_showing = true;
    Dialog d;
    d.error = r.entry->severity == diag::Severity::Error;
    d.title = to_wide(r.entry->title);
    d.cause = to_wide(r.entry->cause);
    d.solution = to_wide(r.entry->solution);
    char full[1000];
    diag::format(r, full, sizeof(full));
    d.clipboard = to_wide(full);
    const char* code_line = std::strstr(full, "Code:");
    std::string code = code_line ? code_line : r.entry->code;
    // Align the two lines for the proportional font.
    if (const auto at = code.find("Code:     "); at != std::string::npos)
        code.replace(at, 10, "Code: ");
    if (const auto at = code.find("\n  Details:  "); at != std::string::npos)
        code.replace(at, 13, "\nDetails: ");
    d.code = to_wide(code.c_str());
    if (!run_dialog(d)) // last resort: the plain system box
        MessageBoxW(nullptr, d.clipboard.c_str(), d.title.c_str(),
                    MB_OK | (d.error ? MB_ICONERROR : MB_ICONWARNING) | MB_TASKMODAL);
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
