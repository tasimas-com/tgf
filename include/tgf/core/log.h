#pragma once
#include "tgf/export.h"

namespace tgf::log {

enum class Level { Debug, Info, Warning, Error, Off };

// The sink receives a formatted, null-terminated UTF-8 message.
using Sink = void (*)(Level level, const char* message, void* user);

TGF_API void set_level(Level minimum) noexcept;
// nullptr restores the default sink (stderr). Set it before starting threads.
TGF_API void set_sink(Sink sink, void* user) noexcept;

#if defined(__GNUC__)
__attribute__((format(printf, 2, 3)))
#endif
// Formats into a stack buffer: no heap allocation. Long messages are truncated.
TGF_API void write(Level level, const char* format, ...) noexcept;

} // namespace tgf::log
