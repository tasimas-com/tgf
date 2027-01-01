#pragma once
// Errors and warnings the person can act on. Rule: TGF first tries to repair a
// problem silently; it reports only when something went wrong or may go wrong.
// Every report has a plain cause, a possible solution and a stable code.
#include "tgf/export.h"

namespace tgf::diag {

enum class Severity { Warning, Error };

enum class Code {
    WindowSizeAdjusted,
    WindowCreationFailed,
    HostWindowMissing,
    ModalWithoutOwner,
    DropUnavailable,
    GpuUnavailable,
    SoftwareGpu,
    NoRenderer,
    GpuLost,
    FrameNotShown,
    OutOfMemory,
    PlatformInitFailed,
    SystemServicesLimited,
    PostWithoutInit,
    ClipboardUnavailable,
    FileDialogFailed,
    LogFileUnavailable,
    InternalAssertion,
    CallbackThrew,
    InputMethodUnavailable,
    FileDialogMissing,
    Count
};

struct Entry {
    const char* code; // e.g. "TGF-GFX-001"
    Severity severity;
    const char* title;
    const char* cause;
    const char* solution;
};

struct Report {
    Code id;
    const Entry* entry;
    const char* detail; // extra facts, e.g. the system's own message; may be empty
    const char* file;   // where TGF detected it
    int line;
};

using Handler = void (*)(const Report& report, void* user);

TGF_API const Entry& describe(Code id) noexcept;
// Every report is logged. Then the handler (if any) is called, and a dialog is
// shown once per code unless dialogs are disabled.
TGF_API void set_handler(Handler handler, void* user) noexcept;
// The environment variable TGF_NO_DIALOGS=1 also disables them (CI, servers).
TGF_API void set_dialogs_enabled(bool enabled) noexcept;
TGF_API bool dialogs_enabled() noexcept;
// Forget which codes were already shown.
TGF_API void reset() noexcept;
// Writes the full report text (title, cause, solution, code, location).
TGF_API void format(const Report& report, char* out, unsigned long long capacity) noexcept;

#if defined(__GNUC__)
__attribute__((format(printf, 4, 5)))
#endif
TGF_API void report(Code id, const char* file, int line, const char* detail_format, ...) noexcept;

} // namespace tgf::diag

#define TGF_REPORT(id, ...) ::tgf::diag::report(::tgf::diag::Code::id, __FILE__, __LINE__, __VA_ARGS__)
