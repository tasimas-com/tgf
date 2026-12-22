#pragma once
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "tgf/color.h"
#include "tgf/window.h"

namespace tgf::detail {

// Internal render hardware interface. It grows with Phase 2.
struct Renderer {
    virtual ~Renderer() = default;
    virtual bool resize(int width, int height) noexcept = 0;
    virtual bool clear_and_present(Color color) noexcept = 0;
    virtual Backend backend() const noexcept = 0;
    virtual const char* name() const noexcept = 0;
};

// Both return nullptr if the backend cannot start.
Renderer* create_cpu_renderer(HWND hwnd) noexcept;
Renderer* create_d3d11_renderer(HWND hwnd) noexcept;

} // namespace tgf::detail
