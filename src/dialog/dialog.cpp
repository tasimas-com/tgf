#include "dialog/dialog.h"

#include <algorithm>
#include <cstring>

#include "dialog/font.h"
#include "tgf/core/utf8.h"

namespace tgf::dialog {
namespace {

// Adobe-like dark theme.
constexpr std::uint32_t kBack = 0xFF323232, kBar = 0xFF262626, kEdge = 0xFF505050,
                        kHeading = 0xFFFFFFFF, kText = 0xFFE1E1E1, kSoft = 0xFFA5A5A5,
                        kBlue = 0xFF1473E6, kBlueHover = 0xFF0D66D0, kBlueDown = 0xFF095ABA,
                        kOutline = 0xFFB3B3B3, kHover = 0xFF404040, kDown = 0xFF4A4A4A,
                        kRed = 0xFFD7373F, kOrange = 0xFFE68619, kFocus = 0xFF378EF0;

constexpr int kUnit = 64; // sub-pixel steps
constexpr int kSamples = 8; // sample lines per pixel row

const Glyph& glyph(const Face& face, char32_t code) noexcept {
    const Glyph* end = face.glyphs + face.glyph_count;
    const Glyph* g = std::lower_bound(face.glyphs, end, code, [](const Glyph& a, char32_t c) {
        return a.code < c;
    });
    if (g != end && g->code == code) return *g;
    return glyph(face, U'?');
}

const Face& face_of(bool bold) noexcept { return bold ? bold_face : regular_face; }

// Width in 1/1000 of a pixel.
long long advance(const std::u32string& text, bool bold, int size) noexcept {
    long long units = 0;
    for (const char32_t c : text) units += glyph(face_of(bold), c).advance;
    return units * size;
}

std::uint32_t blend(std::uint32_t under, std::uint32_t over, int alpha) noexcept { // 0..256
    std::uint32_t out = 0xFF000000;
    for (int shift = 0; shift < 24; shift += 8) {
        const int a = static_cast<int>((under >> shift) & 255);
        const int b = static_cast<int>((over >> shift) & 255);
        out |= static_cast<std::uint32_t>(a + (b - a) * alpha / 256) << shift;
    }
    return out;
}

struct Vertex {
    int x, y; // 1/kUnit pixel
};
using Polygon = std::vector<Vertex>;

// Anti-aliased fill (non-zero winding) using integers only.
void fill_polygons(std::vector<std::uint32_t>& pixels, int width, int height,
                   const std::vector<Polygon>& polygons, std::uint32_t color) {
    int min_x = width * kUnit, min_y = height * kUnit, max_x = 0, max_y = 0;
    for (const Polygon& p : polygons)
        for (const Vertex& v : p) {
            min_x = std::min(min_x, v.x);
            max_x = std::max(max_x, v.x);
            min_y = std::min(min_y, v.y);
            max_y = std::max(max_y, v.y);
        }
    const int left = std::max(0, min_x / kUnit), right = std::min(width, max_x / kUnit + 1);
    const int top = std::max(0, min_y / kUnit), bottom = std::min(height, max_y / kUnit + 1);
    if (left >= right || top >= bottom) return;

    std::vector<int> cover(static_cast<std::size_t>(right - left));
    std::vector<std::pair<int, int>> hits;
    for (int y = top; y < bottom; ++y) {
        std::fill(cover.begin(), cover.end(), 0);
        for (int s = 0; s < kSamples; ++s) {
            const int line = y * kUnit + s * (kUnit / kSamples) + kUnit / (2 * kSamples);
            hits.clear();
            for (const Polygon& p : polygons)
                for (std::size_t i = 0; i < p.size(); ++i) {
                    const Vertex a = p[i], b = p[(i + 1) % p.size()];
                    if ((a.y <= line) == (b.y <= line)) continue;
                    const long long x = a.x + static_cast<long long>(line - a.y) * (b.x - a.x) /
                                                  (b.y - a.y);
                    hits.push_back({static_cast<int>(x), b.y > a.y ? 1 : -1});
                }
            std::sort(hits.begin(), hits.end());
            int winding = 0, start = 0;
            for (const auto& [x, direction] : hits) {
                if (winding == 0) start = x;
                winding += direction;
                if (winding != 0) continue;
                const int from = std::max(start, left * kUnit), to = std::min(x, right * kUnit);
                for (int px = from / kUnit; px * kUnit < to; ++px)
                    cover[static_cast<std::size_t>(px - left)] +=
                        std::min(to, (px + 1) * kUnit) - std::max(from, px * kUnit);
            }
        }
        for (int x = left; x < right; ++x) {
            const int c = cover[static_cast<std::size_t>(x - left)];
            if (c == 0) continue;
            std::uint32_t& pixel = pixels[static_cast<std::size_t>(y) * width + x];
            pixel = blend(pixel, color, c * 256 / (kUnit * kSamples));
        }
    }
}

// A thick straight stroke as a four-corner polygon; only 45 degree and
// axis-aligned strokes are needed.
Polygon stroke(Vertex a, Vertex b, int half) {
    const int dx = b.x > a.x ? 1 : b.x < a.x ? -1 : 0, dy = b.y > a.y ? 1 : b.y < a.y ? -1 : 0;
    const int n = dx && dy ? half * 181 / 256 : half; // half / sqrt(2)
    const int ox = -dy * n, oy = dx * n;
    return {{a.x + ox, a.y + oy}, {b.x + ox, b.y + oy}, {b.x - ox, b.y - oy}, {a.x - ox, a.y - oy}};
}

const char* base_name(const char* path) noexcept {
    const char* name = path;
    for (const char* p = path; *p; ++p)
        if (*p == '/' || *p == '\\') name = p + 1;
    return name;
}

} // namespace

Dialog::Dialog(const diag::Report& report, int scale_percent)
    : scale_(std::clamp(scale_percent, 100, 400)),
      error_(report.entry->severity == diag::Severity::Error) {
    char full[1000];
    diag::format(report, full, sizeof(full));
    clipboard_ = full;

    width_ = px(540);
    bar_ = px(36);
    const int pad = px(24), icon = px(30), column = pad + icon + px(16);
    cross_ = {width_ - bar_, 0, bar_, bar_};

    const diag::Entry& e = *report.entry;
    icon_ = {pad, bar_ + pad, icon, icon};
    int y = bar_ + pad + px(2);
    y = add(e.title, true, px(19), column, y, kHeading) + px(12);
    y = add("What happened", true, px(14), column, y, kSoft) + px(2);
    y = add(e.cause, false, px(15), column, y, kText) + px(12);
    y = add("What you can do", true, px(14), column, y, kSoft) + px(2);
    y = add(e.solution, false, px(15), column, y, kText) + px(14);
    y = add(std::string("Code: ") + e.code + " (" + base_name(report.file) + ":" +
                std::to_string(report.line) + ")",
            false, px(13), column, y, kSoft);
    if (report.detail && *report.detail)
        y = add(std::string("Details: ") + report.detail, false, px(13), column, y, kSoft);

    const int button_y = y + px(22), button_h = px(32), button_w = px(128);
    close_ = {width_ - pad - button_w, button_y, button_w, button_h};
    copy_ = {close_.x - px(12) - button_w, button_y, button_w, button_h};
    height_ = button_y + button_h + pad;
}

const char* Dialog::window_title() const noexcept {
    return error_ ? "Something went wrong" : "Warning";
}

// Wraps `text` into the column and returns the y below it.
int Dialog::add(const std::string& text, bool bold, int size, int x, int top,
                std::uint32_t color) {
    const long long limit = static_cast<long long>(width_ - x - px(24)) * 1000;
    const int line_height = size * 135 / 100;
    std::u32string line, word;
    const auto flush = [&] {
        lines_.push_back({line, bold, size, x, top + size, color});
        top += line_height;
        line.clear();
    };
    const auto place = [&] {
        if (!line.empty() && advance(line + U' ' + word, bold, size) > limit) flush();
        if (!line.empty()) line += U' ';
        for (const char32_t c : word) { // a long path has no spaces: break inside it
            if (!line.empty() && advance(line + c, bold, size) > limit) flush();
            line += c;
        }
        word.clear();
    };
    for (std::size_t at = 0; at < text.size();) {
        const utf8::Decoded d = utf8::decode(text, at);
        at += d.length;
        if (d.code_point == U' ' || d.code_point == U'\n') {
            place();
            if (d.code_point == U'\n') flush();
        } else {
            word += d.code_point;
        }
    }
    place();
    flush();
    return top;
}

void Dialog::fill(Rect r, int radius, std::uint32_t color) noexcept {
    const int r16 = radius * 16;
    for (int y = std::max(0, r.y); y < std::min(height_, r.y + r.h); ++y)
        for (int x = std::max(0, r.x); x < std::min(width_, r.x + r.w); ++x) {
            int inside = 16;
            const int cx = std::clamp(x - r.x, radius, r.w - 1 - radius);
            const int cy = std::clamp(y - r.y, radius, r.h - 1 - radius);
            if (radius > 0 && cx != x - r.x && cy != y - r.y) { // in a corner
                const int centre_x = (r.x + (x - r.x < radius ? radius : r.w - radius)) * 16;
                const int centre_y = (r.y + (y - r.y < radius ? radius : r.h - radius)) * 16;
                inside = 0;
                for (int s = 0; s < 16; ++s) {
                    const int dx = x * 16 + (s % 4) * 4 + 2 - centre_x;
                    const int dy = y * 16 + (s / 4) * 4 + 2 - centre_y;
                    if (dx * dx + dy * dy <= r16 * r16) ++inside;
                }
            }
            std::uint32_t& pixel = pixels_[static_cast<std::size_t>(y) * width_ + x];
            pixel = blend(pixel, color, inside * 16);
        }
}

void Dialog::draw_text(const std::u32string& text, bool bold, int size, int x, int baseline,
                       std::uint32_t color) {
    const Face& face = face_of(bold);
    long long pen = 0; // font units
    std::vector<Polygon> polygons;
    for (const char32_t c : text) {
        const Glyph& g = glyph(face, c);
        polygons.clear();
        for (int i = 0; i < g.contours; ++i) {
            const Contour& contour = face.contours[g.first_contour + i];
            Polygon& p = polygons.emplace_back();
            for (int k = 0; k < contour.count; ++k) {
                const Point point = face.points[contour.first + k];
                p.push_back(
                    {x * kUnit + static_cast<int>((pen + point.x) * size * kUnit / 1000),
                     baseline * kUnit - point.y * size * kUnit / 1000});
            }
        }
        fill_polygons(pixels_, width_, height_, polygons, color);
        pen += g.advance;
    }
}

void Dialog::button(Rect r, const char* label, Part part, bool primary) {
    const bool down = pressed_ == part, over = hover_ == part;
    if (focus_ == part) { // ring around the button
        const int out = px(4), line = px(2);
        fill({r.x - out, r.y - out, r.w + 2 * out, r.h + 2 * out}, (r.h + 2 * out) / 2, kFocus);
        fill({r.x - out + line, r.y - out + line, r.w + 2 * (out - line), r.h + 2 * (out - line)},
             (r.h + 2 * (out - line)) / 2, kBack);
    }
    if (primary) {
        fill(r, r.h / 2, down ? kBlueDown : over ? kBlueHover : kBlue);
    } else {
        const int line = px(2);
        fill(r, r.h / 2, kOutline);
        fill({r.x + line, r.y + line, r.w - 2 * line, r.h - 2 * line}, (r.h - 2 * line) / 2,
             down ? kDown : over ? kHover : kBack);
    }
    std::u32string text;
    for (const char* c = label; *c; ++c) text += static_cast<char32_t>(*c);
    const int size = px(14);
    const int text_w = static_cast<int>(advance(text, true, size) / 1000);
    draw_text(text, true, size, r.x + (r.w - text_w) / 2, r.y + (r.h + size * 65 / 100) / 2,
              kHeading);
}

const std::vector<std::uint32_t>& Dialog::paint() {
    pixels_.assign(static_cast<std::size_t>(width_) * height_, kBack);
    const int edge = px(1);

    fill({0, 0, width_, bar_}, 0, kBar);
    std::u32string title;
    for (const char* c = window_title(); *c; ++c) title += static_cast<char32_t>(*c);
    draw_text(title, false, px(14), px(14), px(23), kText);

    if (hover_ == Part::Cross) fill(cross_, 0, pressed_ == Part::Cross ? kDown : kHover);
    const int cx = (cross_.x + cross_.w / 2) * kUnit, cy = (cross_.h / 2) * kUnit;
    const int arm = px(5) * kUnit, half = px(1) * kUnit * 3 / 4;
    fill_polygons(pixels_, width_, height_,
                  {stroke({cx - arm, cy - arm}, {cx + arm, cy + arm}, half)}, kText);
    fill_polygons(pixels_, width_, height_,
                  {stroke({cx + arm, cy - arm}, {cx - arm, cy + arm}, half)}, kText);

    // Warning triangle or error octagon with an exclamation mark.
    const int l = icon_.x * kUnit, t = icon_.y * kUnit, s = icon_.w * kUnit;
    if (error_) {
        const int c = s * 29 / 100;
        fill_polygons(pixels_, width_, height_,
                      {{{l + c, t}, {l + s - c, t}, {l + s, t + c}, {l + s, t + s - c},
                        {l + s - c, t + s}, {l + c, t + s}, {l, t + s - c}, {l, t + c}}},
                      kRed);
    } else {
        fill_polygons(pixels_, width_, height_,
                      {{{l + s / 2, t}, {l + s, t + s * 9 / 10}, {l, t + s * 9 / 10}}}, kOrange);
    }
    const int mid = l + s / 2, bar_half = s / 16;
    const std::uint32_t mark = error_ ? kHeading : kBack;
    fill_polygons(pixels_, width_, height_,
                  {stroke({mid, t + s * 30 / 100}, {mid, t + s * 56 / 100}, bar_half)}, mark);
    fill_polygons(pixels_, width_, height_,
                  {stroke({mid, t + s * 65 / 100}, {mid, t + s * 77 / 100}, bar_half)}, mark);

    for (const Line& line : lines_)
        draw_text(line.text, line.bold, line.size, line.x, line.baseline, line.color);

    button(copy_, copied_ ? "Copied" : "Copy details", Part::Copy, false);
    button(close_, "Close", Part::Close, true);

    fill({0, 0, width_, edge}, 0, kEdge);
    fill({0, height_ - edge, width_, edge}, 0, kEdge);
    fill({0, 0, edge, height_}, 0, kEdge);
    fill({width_ - edge, 0, edge, height_}, 0, kEdge);
    return pixels_;
}

Dialog::Part Dialog::part_at(int x, int y) const noexcept {
    if (copy_.contains(x, y)) return Part::Copy;
    if (close_.contains(x, y)) return Part::Close;
    if (cross_.contains(x, y)) return Part::Cross;
    return Part::None;
}

Action Dialog::mouse_move(int x, int y) noexcept {
    const Part part = part_at(x, y);
    if (part == hover_) return Action::None;
    hover_ = part;
    return Action::Repaint;
}

Action Dialog::mouse_down(int x, int y) noexcept {
    pressed_ = hover_ = part_at(x, y);
    if (pressed_ != Part::None) return Action::Repaint;
    return title_bar().contains(x, y) ? Action::Drag : Action::None;
}

Action Dialog::mouse_up(int x, int y) noexcept {
    const Part was = pressed_, part = part_at(x, y);
    pressed_ = Part::None;
    if (was == Part::None) return Action::None;
    if (part != was) return Action::Repaint; // dragged away: cancelled
    return part == Part::Copy ? Action::Copy : Action::Close;
}

Action Dialog::key(Key key) noexcept {
    switch (key) {
    case Key::Escape: return Action::Close;
    case Key::Tab:
        focus_ = focus_ == Part::Close ? Part::Copy : Part::Close;
        return Action::Repaint;
    case Key::Enter:
    case Key::Space: return focus_ == Part::Copy ? Action::Copy : Action::Close;
    }
    return Action::None;
}

} // namespace tgf::dialog
