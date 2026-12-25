#pragma once
#include "tgf/color.h"
#include "tgf/window.h"

namespace tgf::detail {

// Internal render hardware interface. It grows with Phase 2.
// `target` is an HWND on Windows and an NSView* on macOS.
struct Renderer {
    virtual ~Renderer() = default;
    virtual bool resize(int width, int height) noexcept = 0;
    virtual bool clear_and_present(Color color) noexcept = 0;
    virtual Backend backend() const noexcept = 0;
    virtual const char* name() const noexcept = 0;
};

// All return nullptr if the backend cannot start.
Renderer* create_cpu_renderer(void* target) noexcept;
Renderer* create_gpu_renderer(void* target) noexcept; // Direct3D 11 or Metal

} // namespace tgf::detail
