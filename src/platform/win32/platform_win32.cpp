#include <atomic>
#include <mutex>
#include <vector>

#include "platform/win32/win32_common.h"

#include <ole2.h>
#include <shobjidl.h>

#include "tgf/platform.h"

namespace tgf {

namespace win32 {

HINSTANCE this_module() noexcept {
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                           GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&this_module), &module);
    return module;
}

std::string to_utf8(const wchar_t* text, int length) noexcept {
    if (!text) return {};
    if (length < 0) length = lstrlenW(text);
    if (length == 0) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, text, length, nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<std::size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, length, out.data(), n, nullptr, nullptr);
    return out;
}

std::wstring to_wide(const char* utf8) noexcept {
    if (!utf8 || !*utf8) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, nullptr, 0);
    if (n <= 1) return {};
    std::wstring out(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8, -1, out.data(), n);
    out.resize(static_cast<std::size_t>(n - 1));
    return out;
}

std::string system_error(DWORD error) noexcept {
    wchar_t message[256] = L"";
    const DWORD length =
        FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, error,
                       0, message, ARRAYSIZE(message), nullptr);
    std::string text = "system error " + std::to_string(error);
    if (length) text += ": " + to_utf8(message, static_cast<int>(length));
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) text.pop_back();
    return text;
}

} // namespace win32

namespace platform {
namespace {

constexpr wchar_t kMessageClass[] = L"TgfMessageWindow";
constexpr UINT kRunTasks = WM_APP + 1;

struct PendingTask {
    Task task;
    void* user;
};

std::mutex g_mutex;
std::vector<PendingTask> g_tasks;
HWND g_message_window = nullptr; // guarded by g_mutex
bool g_ole = false;
std::atomic<bool> g_quit{false};

void run_tasks() noexcept {
    std::vector<PendingTask> tasks;
    {
        const std::lock_guard lock(g_mutex);
        tasks.swap(g_tasks);
    }
    for (const PendingTask& t : tasks) {
        try {
            t.task(t.user);
        } catch (...) {
            TGF_REPORT(CallbackThrew, "a task posted to the UI thread threw");
        }
    }
}

LRESULT CALLBACK message_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == kRunTasks) {
        run_tasks();
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// Other programs hold the clipboard briefly: retry silently before reporting.
bool open_clipboard(HWND owner) noexcept {
    for (int attempt = 0; attempt < 10; ++attempt) {
        if (OpenClipboard(owner)) return true;
        Sleep(static_cast<DWORD>(5 + attempt * 5));
    }
    TGF_REPORT(ClipboardUnavailable, "%s", win32::system_error(GetLastError()).c_str());
    return false;
}

std::size_t read_clipboard(UINT format, void* out, std::size_t capacity, bool text) noexcept {
    if (!format || !IsClipboardFormatAvailable(format) || !open_clipboard(nullptr)) return 0;
    std::size_t needed = 0;
    if (HANDLE handle = GetClipboardData(format)) {
        if (const void* data = GlobalLock(handle)) {
            std::string utf8;
            const char* bytes = static_cast<const char*>(data);
            std::size_t size = GlobalSize(handle);
            if (text) {
                // Never trust the sender to have terminated the string.
                const auto* wide = static_cast<const wchar_t*>(data);
                std::size_t length = 0;
                while (length < size / sizeof(wchar_t) && wide[length]) ++length;
                utf8 = win32::to_utf8(wide, static_cast<int>(length));
                bytes = utf8.c_str();
                size = utf8.size() + 1;
            }
            needed = size;
            if (out && capacity) CopyMemory(out, bytes, size < capacity ? size : capacity);
            GlobalUnlock(handle);
        }
    }
    CloseClipboard();
    return needed;
}

bool write_clipboard(UINT format, const void* data, std::size_t size) noexcept {
    if (!format || !data || !size) return false;
    // The clipboard needs an owner window for SetClipboardData to succeed.
    HWND owner;
    {
        const std::lock_guard lock(g_mutex);
        owner = g_message_window;
    }
    if (!owner) return false;
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, size);
    if (!memory) return false;
    if (void* target = GlobalLock(memory)) {
        CopyMemory(target, data, size);
        GlobalUnlock(memory);
        if (open_clipboard(owner)) {
            const bool ok = EmptyClipboard() && SetClipboardData(format, memory);
            CloseClipboard();
            if (ok) return true; // the system owns the memory now
        }
    }
    GlobalFree(memory);
    return false;
}

template <class T>
void release(T*& p) noexcept {
    if (p) p->Release();
    p = nullptr;
}

void report_path(IShellItem* item, PathCallback callback, void* user) noexcept {
    PWSTR path = nullptr;
    if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
        const std::string utf8 = win32::to_utf8(path);
        if (callback) callback(utf8.c_str(), user);
        CoTaskMemFree(path);
    }
}

} // namespace

bool init(bool dpi_aware) noexcept {
    {
        const std::lock_guard lock(g_mutex);
        if (g_message_window) return true;
    }
    if (dpi_aware) SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = message_proc;
    wc.hInstance = win32::this_module();
    wc.lpszClassName = kMessageClass;
    if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        TGF_REPORT(PlatformInitFailed, "%s", win32::system_error(GetLastError()).c_str());
        return false;
    }
    HWND hwnd = CreateWindowExW(0, kMessageClass, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr,
                                win32::this_module(), nullptr);
    if (!hwnd) {
        TGF_REPORT(PlatformInitFailed, "%s", win32::system_error(GetLastError()).c_str());
        return false;
    }

    g_ole = SUCCEEDED(OleInitialize(nullptr)); // fails on a multithreaded apartment
    g_quit = false;
    {
        const std::lock_guard lock(g_mutex);
        g_message_window = hwnd;
    }
    if (!g_ole) TGF_REPORT(SystemServicesLimited, "the UI thread is in a multithreaded apartment");
    return true;
}

void shutdown() noexcept {
    HWND hwnd;
    {
        const std::lock_guard lock(g_mutex);
        hwnd = g_message_window;
        g_message_window = nullptr;
        g_tasks.clear();
    }
    if (!hwnd) return;
    DestroyWindow(hwnd);
    UnregisterClassW(kMessageClass, win32::this_module());
    if (g_ole) OleUninitialize();
    g_ole = false;
}

bool poll() noexcept {
    MSG msg;
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) {
            g_quit = true;
            break;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    win32::show_pending_reports();
    return !g_quit;
}

bool wait(int timeout_ms) noexcept {
    win32::show_pending_reports();
    if (!g_quit)
        MsgWaitForMultipleObjectsEx(0, nullptr,
                                    timeout_ms < 0 ? INFINITE : static_cast<DWORD>(timeout_ms),
                                    QS_ALLINPUT, MWMO_INPUTAVAILABLE);
    return poll();
}

void quit() noexcept { g_quit = true; }

bool post(Task task, void* user) noexcept {
    if (!task) return false;
    bool sent = false;
    {
        const std::lock_guard lock(g_mutex);
        if (g_message_window) {
            // One message is enough for any number of queued tasks.
            const bool need_wake = g_tasks.empty();
            g_tasks.push_back({task, user});
            sent = !need_wake || PostMessageW(g_message_window, kRunTasks, 0, 0);
            if (!sent) g_tasks.pop_back();
        }
    }
    if (!sent) TGF_REPORT(PostWithoutInit, "no running event loop"); // outside the lock
    return sent;
}

void cursor_position(int& x, int& y) noexcept {
    POINT p{};
    GetCursorPos(&p);
    x = p.x;
    y = p.y;
}

bool set_clipboard_text(const char* utf8) noexcept {
    if (!utf8) return false;
    const std::wstring wide = win32::to_wide(utf8);
    return write_clipboard(CF_UNICODETEXT, wide.c_str(), (wide.size() + 1) * sizeof(wchar_t));
}

std::size_t get_clipboard_text(char* out, std::size_t capacity) noexcept {
    return read_clipboard(CF_UNICODETEXT, out, capacity, true);
}

bool set_clipboard_data(const char* format, const void* data, std::size_t size) noexcept {
    const std::wstring name = win32::to_wide(format);
    return !name.empty() && write_clipboard(RegisterClipboardFormatW(name.c_str()), data, size);
}

std::size_t get_clipboard_data(const char* format, void* out, std::size_t capacity) noexcept {
    const std::wstring name = win32::to_wide(format);
    if (name.empty()) return 0;
    return read_clipboard(RegisterClipboardFormatW(name.c_str()), out, capacity, false);
}

bool file_dialog(const FileDialog& desc, PathCallback callback, void* user) noexcept {
    IFileDialog* dialog = nullptr;
    const auto create = [&] {
        return CoCreateInstance(desc.save ? CLSID_FileSaveDialog : CLSID_FileOpenDialog, nullptr,
                                CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog));
    };
    HRESULT hr = create();
    if (hr == CO_E_NOTINITIALIZED) { // repair: the caller never initialised COM
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        hr = create();
    }
    if (FAILED(hr)) {
        TGF_REPORT(FileDialogFailed, "0x%08lX", static_cast<unsigned long>(hr));
        return false;
    }

    DWORD options = 0;
    dialog->GetOptions(&options);
    options |= FOS_FORCEFILESYSTEM;
    if (desc.multiple && !desc.save) options |= FOS_ALLOWMULTISELECT;
    dialog->SetOptions(options);
    if (desc.title) dialog->SetTitle(desc.title);
    if (desc.filter_name && desc.filter_pattern) {
        const COMDLG_FILTERSPEC filter{desc.filter_name, desc.filter_pattern};
        dialog->SetFileTypes(1, &filter);
    }

    HWND owner = desc.owner ? static_cast<HWND>(desc.owner->native_handle()) : nullptr;
    const HRESULT shown = dialog->Show(owner);
    bool ok = SUCCEEDED(shown);
    if (!ok && shown != HRESULT_FROM_WIN32(ERROR_CANCELLED)) // cancelling is not an error
        TGF_REPORT(FileDialogFailed, "0x%08lX", static_cast<unsigned long>(shown));
    if (ok && !desc.save) {
        IFileOpenDialog* open = nullptr;
        IShellItemArray* items = nullptr;
        DWORD count = 0;
        ok = SUCCEEDED(dialog->QueryInterface(IID_PPV_ARGS(&open))) &&
             SUCCEEDED(open->GetResults(&items)) && SUCCEEDED(items->GetCount(&count));
        for (DWORD i = 0; ok && i < count; ++i) {
            IShellItem* item = nullptr;
            if (SUCCEEDED(items->GetItemAt(i, &item))) report_path(item, callback, user);
            release(item);
        }
        release(items);
        release(open);
    } else if (ok) {
        IShellItem* item = nullptr;
        ok = SUCCEEDED(dialog->GetResult(&item));
        if (ok) report_path(item, callback, user);
        release(item);
    }
    release(dialog);
    return ok;
}

} // namespace platform
} // namespace tgf
