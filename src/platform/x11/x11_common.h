#pragma once
// Internal to the Linux (X11) sources. TGF headers come first: Xlib defines
// macros such as None that would break them.
#include <cstdint>
#include <string>

#include "tgf/diagnostics.h"
#include "tgf/platform.h"
#include "tgf/window.h"

#include <X11/XKBlib.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#undef None

namespace tgf::x11 {

inline constexpr unsigned long kNone = 0;

struct Atoms {
    Atom wm_delete, wm_protocols, net_ping, net_name, net_pid, net_state, net_modal, net_max_h,
        net_max_v, net_above, net_type, net_type_dialog, net_moveresize, motif_hints, utf8,
        targets, clipboard, incr, transfer, resource_manager, xdnd_aware, xdnd_enter,
        xdnd_position, xdnd_status, xdnd_leave, xdnd_drop, xdnd_finished, xdnd_selection,
        xdnd_type_list, xdnd_copy, uri_list, text_utf8, text_plain;
};

struct Connection {
    Display* dpy = nullptr;
    int screen = 0;
    ::Window root = 0;
    ::Window helper = 0; // owns the clipboard
    XIM im = nullptr;
    int xkb_event = -1;
    Atoms atoms{};
};

// What a renderer draws into (the `target` of create_*_renderer).
struct NativeTarget {
    Display* dpy;
    ::Window window;
    Visual* visual;
    int depth;
};

// Opens the display on first use; nullptr when there is none.
Connection* connection() noexcept;
void close_connection() noexcept;
// Handles every queued event and pending redraw, without blocking.
void pump() noexcept;
// Sleeps until the display, the wake-up pipe or `extra_fd` has data.
void sleep_until_event(int timeout_ms, int extra_fd) noexcept;

// window_x11.cpp
void window_event(XEvent& event) noexcept;
void flush_redraws() noexcept;
bool has_windows() noexcept;
void drop(::Window window, EventType type, const char* text, int x, int y) noexcept;
bool accepts_input(::Window window) noexcept;
void block_window(::Window window, bool block) noexcept; // while a child process asks
void block_all(bool block) noexcept;                     // while an error dialog is open
void scale_changed() noexcept;
float scale() noexcept;

// clipboard_x11.cpp and dnd_x11.cpp return true when they used the event.
bool clipboard_event(XEvent& event) noexcept;
bool dnd_event(XEvent& event) noexcept;
// Reads a property, following the incremental protocol; false on timeout.
bool read_property(::Window window, Atom property, std::string& out) noexcept;

// message_box_x11.cpp
void show_pending_reports() noexcept;

std::string to_utf8(const wchar_t* text) noexcept; // wchar_t is UTF-32 here
void append_utf8(std::string& out, char32_t code) noexcept;

} // namespace tgf::x11
