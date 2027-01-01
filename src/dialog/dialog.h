#pragma once
// TGF's message box. It is drawn here, into plain memory, so it looks the same
// on every system and keeps working when TGF's renderer is what failed. Each
// platform only opens a borderless window, copies the pixels and forwards input.
// Sizes are whole numbers throughout: every computer produces identical pixels.
#include <cstdint>
#include <string>
#include <vector>

#include "tgf/diagnostics.h"

namespace tgf::dialog {

enum class Action {
    None,
    Repaint,
    Copy,  // put clipboard_text() on the clipboard, then call mark_copied()
    Close,
    Drag,  // the title bar was pressed: move the window with the pointer
};
enum class Key { Enter, Escape, Space, Tab };

struct Rect {
    int x = 0, y = 0, w = 0, h = 0;
    bool contains(int px, int py) const noexcept {
        return px >= x && px < x + w && py >= y && py < y + h;
    }
};

class Dialog {
public:
    // `scale_percent` is 100 at 96 DPI.
    Dialog(const diag::Report& report, int scale_percent);

    int width() const noexcept { return width_; }
    int height() const noexcept { return height_; }
    const char* window_title() const noexcept;
    const std::string& clipboard_text() const noexcept { return clipboard_; }

    // width() * height() pixels, 0xAARRGGBB.
    const std::vector<std::uint32_t>& paint();

    Action mouse_move(int x, int y) noexcept; // (-1, -1) when the pointer leaves
    Action mouse_down(int x, int y) noexcept;
    Action mouse_up(int x, int y) noexcept;
    Action key(Key key) noexcept;
    void mark_copied() noexcept { copied_ = true; }

    Rect copy_button() const noexcept { return copy_; }
    Rect close_button() const noexcept { return close_; }
    Rect close_cross() const noexcept { return cross_; }
    Rect title_bar() const noexcept { return {0, 0, width_, bar_}; }

private:
    enum class Part { None, Copy, Close, Cross };
    struct Line {
        std::u32string text;
        bool bold;
        int size, x, baseline; // pixels
        std::uint32_t color;
    };

    int px(int value) const noexcept { return (value * scale_ + 50) / 100; }
    Part part_at(int x, int y) const noexcept;
    int add(const std::string& text, bool bold, int size, int x, int top, std::uint32_t color);
    void fill(Rect r, int radius, std::uint32_t color) noexcept;
    void draw_text(const std::u32string& text, bool bold, int size, int x, int baseline,
                   std::uint32_t color);
    void button(Rect r, const char* label, Part part, bool primary);

    int scale_, width_ = 0, height_ = 0, bar_ = 0;
    bool error_ = false, copied_ = false;
    Part hover_ = Part::None, pressed_ = Part::None, focus_ = Part::None;
    Rect copy_, close_, cross_, icon_;
    std::vector<Line> lines_;
    std::vector<std::uint32_t> pixels_;
    std::string clipboard_;
};

} // namespace tgf::dialog
