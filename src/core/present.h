#pragma once
#include "tgf/diagnostics.h"

namespace tgf::detail {
// Shows TGF's own dialog. Implemented per platform; does nothing where TGF has
// no windows yet (the console and log still receive the report).
// Errors are shown at once, warnings from the event loop.
void present_dialog(const diag::Report& report) noexcept;
} // namespace tgf::detail
