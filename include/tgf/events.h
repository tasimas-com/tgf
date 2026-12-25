#pragma once
#include <cstdint>

namespace tgf {

enum class EventType : std::uint8_t {
    CloseRequested, // return true from the handler to keep the window open
    Resized,        // width, height (client pixels)
    Moved,          // x, y (client origin on screen)
    FocusGained,
    FocusLost,
    DpiChanged, // scale
    KeyDown,    // key, scancode, repeat, mods
    KeyUp,
    Text,           // text: committed UTF-8, including IME results
    ImeComposition, // text: uncommitted UTF-8, ime_cursor
    ImeEnd,
    MouseMove, // x, y
    MouseDown, // button, x, y
    MouseUp,
    MouseLeave,
    Wheel,       // wheel_x, wheel_y in notches (fractional on precise devices)
    PointerDown, // touch and pen: pointer, pointer_id, pressure, tilt_x, tilt_y
    PointerMove,
    PointerUp,
    InputLanguageChanged,
    DropFile, // text: UTF-8 path, one event per file
    DropText, // text: UTF-8
};

enum class MouseButton : std::uint8_t { None, Left, Right, Middle, X1, X2 };
enum class PointerType : std::uint8_t { Mouse, Touch, Pen };

// Event::key uses the same values on every platform. Letters and digits are
// their uppercase ASCII codes.
namespace key {
inline constexpr int Backspace = 0x08, Tab = 0x09, Enter = 0x0D, Escape = 0x1B, Space = 0x20,
                     PageUp = 0x21, PageDown = 0x22, End = 0x23, Home = 0x24, Left = 0x25,
                     Up = 0x26, Right = 0x27, Down = 0x28, Delete = 0x2E, F1 = 0x70;
}

enum Modifier : std::uint8_t {
    ModShift = 1,
    ModCtrl = 2,
    ModAlt = 4,
    ModSuper = 8,
};

struct Event {
    EventType type{};
    std::uint8_t mods = 0;
    MouseButton button = MouseButton::None;
    PointerType pointer = PointerType::Mouse;
    bool repeat = false;
    int x = 0, y = 0;
    int width = 0, height = 0;
    int key = 0;      // see tgf::key (layout dependent)
    int scancode = 0; // physical key, platform specific
    int ime_cursor = 0;
    std::uint32_t pointer_id = 0;
    float scale = 1.0f;
    float wheel_x = 0, wheel_y = 0;
    float pressure = 0;           // 0..1
    float tilt_x = 0, tilt_y = 0; // degrees
    const char* text = nullptr;   // valid only during the handler call
};

const char* event_name(EventType type) noexcept;

inline const char* event_name(EventType type) noexcept {
    static constexpr const char* kNames[] = {
        "CloseRequested", "Resized",     "Moved",       "FocusGained", "FocusLost",
        "DpiChanged",     "KeyDown",     "KeyUp",       "Text",        "ImeComposition",
        "ImeEnd",         "MouseMove",   "MouseDown",   "MouseUp",     "MouseLeave",
        "Wheel",          "PointerDown", "PointerMove", "PointerUp",   "InputLanguageChanged",
        "DropFile",       "DropText"};
    return kNames[static_cast<int>(type)];
}

} // namespace tgf
