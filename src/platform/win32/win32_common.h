#pragma once
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <string>

#include "tgf/diagnostics.h"
#include "tgf/window.h"

namespace tgf::win32 {

HINSTANCE this_module() noexcept;
std::string to_utf8(const wchar_t* text, int length = -1) noexcept;
std::wstring to_wide(const char* utf8) noexcept;

// Delivers an event to the window's handler; safe if the handler destroys it.
bool emit(Window::Impl& impl, const Event& event) noexcept;

// "system error 5: Access is denied." for the Details line.
std::string system_error(DWORD error) noexcept;

// Implemented in message_box.cpp.
void show_report(const diag::Report& report) noexcept;
// Shows warnings queued by present_dialog().
void show_pending_reports() noexcept;

// Implemented in drag_drop.cpp.
void* register_drop_target(HWND hwnd, Window::Impl& impl) noexcept;
void revoke_drop_target(HWND hwnd, void* target) noexcept;

} // namespace tgf::win32
