#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

#include "tgf/export.h"

namespace tgf {
class Window;
}

namespace tgf::platform {

// Call once on the UI thread. It prepares cross-thread posting, drag and drop
// and file dialogs. Set `dpi_aware` to false inside a plugin: DPI awareness
// belongs to the host process.
TGF_API bool init(bool dpi_aware = true) noexcept;
// Call on the same thread, after destroying all windows.
TGF_API void shutdown() noexcept;

// Handles all pending messages without blocking. Returns false after quit().
TGF_API bool poll() noexcept;
// Sleeps until a message arrives or `timeout_ms` passes (-1: no limit), then
// handles pending messages. Uses no CPU while asleep.
TGF_API bool wait(int timeout_ms = -1) noexcept;
TGF_API void quit() noexcept; // UI thread

using Task = void (*)(void* user);
// Thread safe. Runs `task` on the UI thread and wakes it, also during a window
// resize. Returns false if init() was not called.
TGF_API bool post(Task task, void* user) noexcept;

// Mouse position in the screen coordinates used by WindowDesc::x and y.
TGF_API void cursor_position(int& x, int& y) noexcept;

// Clipboard. `format` is a name such as "application/x-tasimas-layer".
// The getters copy up to `capacity` bytes and return the size needed (0: none).
TGF_API bool set_clipboard_text(const char* utf8) noexcept;
TGF_API std::size_t get_clipboard_text(char* out, std::size_t capacity) noexcept;
TGF_API bool set_clipboard_data(const char* format, const void* data, std::size_t size) noexcept;
TGF_API std::size_t get_clipboard_data(const char* format, void* out,
                                       std::size_t capacity) noexcept;

inline std::string clipboard_text() {
    std::string text(get_clipboard_text(nullptr, 0), '\0');
    if (!text.empty()) {
        get_clipboard_text(text.data(), text.size());
        text.resize(text.size() - 1); // drop the terminator
    }
    return text;
}

struct FileDialog {
    const wchar_t* title = nullptr;
    const wchar_t* filter_name = nullptr;    // e.g. L"Images"
    const wchar_t* filter_pattern = nullptr; // e.g. L"*.png;*.jpg"
    const Window* owner = nullptr;
    bool save = false;
    bool multiple = false; // open only
};
using PathCallback = void (*)(const char* utf8_path, void* user);
// Shows the native dialog. Returns false if cancelled or unavailable.
TGF_API bool file_dialog(const FileDialog& dialog, PathCallback callback, void* user) noexcept;

} // namespace tgf::platform
