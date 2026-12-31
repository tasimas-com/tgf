#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>

#include "core/present.h"
#include "tgf/core/log.h"

namespace tgf::diag {
namespace {

constexpr Severity W = Severity::Warning;
constexpr Severity E = Severity::Error;

// Order must match Code. Never renumber a published code.
constexpr Entry kEntries[] = {
    {"TGF-WIN-001", W, "Window size was adjusted",
     "The requested window size was zero, negative or larger than any screen can show, so TGF used a safe size instead.",
     "Check the width and height given to the window, including values loaded from a saved layout."},
    {"TGF-WIN-002", E, "The window could not be opened",
     "The operating system refused to create the window, even after TGF tried a second time. It may be out of window resources.",
     "Close other applications or unused windows and try again. If it keeps happening, restart the computer."},
    {"TGF-WIN-003", E, "No host window to embed in",
     "An embedded view (for example a plugin editor) was requested, but the host window was not provided or no longer exists.",
     "Open the plugin editor again from the host. Developers: pass the host's live view handle as the parent."},
    {"TGF-WIN-004", W, "Dialog opened without blocking",
     "A modal dialog was requested without an open window to belong to, so it was opened as a normal window.",
     "Close it when you are done. Developers: give modal dialogs an open owner window."},
    {"TGF-WIN-005", W, "Drag and drop is not available",
     "The system did not let this window receive files or text dragged from other applications.",
     "Use the File menu or copy and paste instead. Restarting the application may restore it."},
    {"TGF-GFX-001", W, "Graphics card not used",
     "The graphics driver could not start, so TGF is drawing with the processor. The application works but may be slower.",
     "Update the graphics driver from the computer or card maker, then restart the application."},
    {"TGF-GFX-002", W, "Software graphics in use",
     "No usable graphics hardware was found, so the system is emulating it. Animations may be slow.",
     "Install the graphics driver for your card. In a virtual machine or remote session, enable graphics acceleration."},
    {"TGF-GFX-003", E, "Nothing can be drawn",
     "Neither the graphics card nor the processor renderer could start for this window.",
     "Restart the application. If it persists, free some memory, update the graphics driver and restart the computer."},
    {"TGF-GFX-004", W, "Graphics card stopped responding",
     "The graphics driver reset or was updated while running. TGF switched to processor drawing so your work is not lost.",
     "Save your work and restart the application to use the graphics card again."},
    {"TGF-GFX-005", E, "The window cannot be refreshed",
     "A new picture could not be delivered to the screen.",
     "Resize or reopen the window. If it stays frozen, save your work and restart the application."},
    {"TGF-MEM-001", E, "Not enough memory",
     "The computer could not provide the memory needed to draw a window of this size.",
     "Make the window smaller, close other applications, then try again."},
    {"TGF-PLT-001", E, "The user interface could not start",
     "The system refused a basic resource that every window needs.",
     "Restart the application. If it persists, restart the computer and check that you are in a desktop session."},
    {"TGF-PLT-002", W, "Some system features are unavailable",
     "Another part of this program prepared the system in an incompatible way, so drag and drop and some dialogs may not work.",
     "Developers: call the TGF start-up function on the UI thread before other libraries that initialise COM."},
    {"TGF-PLT-003", W, "A background result was not delivered",
     "A background task tried to update the interface before it had started or after it had shut down.",
     "Repeat the action. Developers: stop worker threads before shutting down the interface."},
    {"TGF-CLP-001", W, "Clipboard is busy",
     "The clipboard stayed locked after several attempts, usually because another program is holding it.",
     "Try copying or pasting again. Clipboard managers and remote desktop tools are the usual cause."},
    {"TGF-DLG-001", W, "The file window could not be shown",
     "The system's open or save window failed to start.",
     "Try again. If it persists, drag the file onto the application or restart it."},
    {"TGF-LOG-001", W, "Log file cannot be written",
     "The chosen log file and the temporary folder are both not writable, so messages only go to the console.",
     "Check free disk space and folder permissions."},
    {"TGF-INT-001", E, "Internal check failed",
     "The application reached a state that should be impossible. It will close to protect your data.",
     "Restart it and send this message to the development team."},
    {"TGF-INT-002", E, "An action failed unexpectedly",
     "Code reacting to an event stopped with an error. TGF caught it and kept the application running.",
     "Save your work under a new name, restart, and send this message to the development team."},
    {"TGF-PLT-004", W, "Special characters may not be typed",
     "The system's text input method could not start, so accented and Asian characters may not work.",
     "Start your input method (IBus or Fcitx) or check the language settings, then restart the application."},
    {"TGF-DLG-002", W, "No program to show the file window",
     "This desktop has no tool that can show the open or save window.",
     "Install zenity or kdialog (for example: sudo apt install zenity), or drag the file onto the window."},
};
static_assert(sizeof(kEntries) / sizeof(kEntries[0]) == static_cast<std::size_t>(Code::Count));

std::atomic<Handler> g_handler{nullptr};
std::atomic<void*> g_user{nullptr};
std::atomic<bool> g_dialogs{true};
std::atomic<unsigned> g_shown{0}; // one bit per code
static_assert(static_cast<int>(Code::Count) <= 32);

bool disabled_by_environment() noexcept {
    const char* value = std::getenv("TGF_NO_DIALOGS");
    return value && *value && *value != '0';
}

const char* base_name(const char* path) noexcept {
    const char* name = path;
    for (const char* p = path; *p; ++p)
        if (*p == '/' || *p == '\\') name = p + 1;
    return name;
}

} // namespace

const Entry& describe(Code id) noexcept {
    const auto i = static_cast<std::size_t>(id);
    return kEntries[i < static_cast<std::size_t>(Code::Count)
                        ? i
                        : static_cast<std::size_t>(Code::InternalAssertion)];
}

void set_handler(Handler handler, void* user) noexcept {
    g_user = user;
    g_handler = handler;
}
void set_dialogs_enabled(bool enabled) noexcept { g_dialogs = enabled; }
bool dialogs_enabled() noexcept { return g_dialogs && !disabled_by_environment(); }
void reset() noexcept { g_shown = 0; }

void format(const Report& r, char* out, unsigned long long capacity) noexcept {
    if (!out || !capacity) return;
    std::snprintf(out, static_cast<std::size_t>(capacity),
                  "%s: %s\n  Cause:    %s\n  Solution: %s\n  Code:     %s (%s:%d)%s%s",
                  r.entry->severity == Severity::Error ? "ERROR" : "WARNING", r.entry->title,
                  r.entry->cause, r.entry->solution, r.entry->code, base_name(r.file), r.line,
                  *r.detail ? "\n  Details:  " : "", r.detail);
}

void report(Code id, const char* file, int line, const char* detail_format, ...) noexcept {
    char detail[384] = "";
    if (detail_format) {
        va_list args;
        va_start(args, detail_format);
        std::vsnprintf(detail, sizeof(detail), detail_format, args);
        va_end(args);
    }
    const Report r{id, &describe(id), detail, file ? file : "", line};

    char text[1000];
    format(r, text, sizeof(text));
    log::write(r.entry->severity == Severity::Error ? log::Level::Error : log::Level::Warning,
               "%s", text);
    if (const Handler handler = g_handler.load()) handler(r, g_user.load());

    const unsigned bit = 1u << static_cast<unsigned>(id);
    if (dialogs_enabled() && !(g_shown.fetch_or(bit) & bit)) detail::present_dialog(r);
}

} // namespace tgf::diag
