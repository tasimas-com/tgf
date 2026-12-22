#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>

#include "tgf/export.h"

namespace tgf {

struct Vec2 {
    float x = 0, y = 0;
    friend constexpr Vec2 operator+(Vec2 a, Vec2 b) noexcept { return {a.x + b.x, a.y + b.y}; }
    friend constexpr Vec2 operator-(Vec2 a, Vec2 b) noexcept { return {a.x - b.x, a.y - b.y}; }
    friend constexpr Vec2 operator*(Vec2 a, float s) noexcept { return {a.x * s, a.y * s}; }
    friend constexpr bool operator==(Vec2, Vec2) noexcept = default;
};

// Half-open rectangle: left/top are inside, right/bottom are not.
struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
    constexpr bool empty() const noexcept { return w <= 0 || h <= 0; }
    constexpr bool contains(Vec2 p) const noexcept {
        return p.x >= x && p.y >= y && p.x < x + w && p.y < y + h;
    }
    friend constexpr bool operator==(const Rect&, const Rect&) noexcept = default;
};

constexpr Rect intersect(const Rect& a, const Rect& b) noexcept {
    const float x0 = std::max(a.x, b.x), y0 = std::max(a.y, b.y);
    const float x1 = std::min(a.x + a.w, b.x + b.w), y1 = std::min(a.y + a.h, b.y + b.h);
    return x1 > x0 && y1 > y0 ? Rect{x0, y0, x1 - x0, y1 - y0} : Rect{};
}

// Smallest rectangle covering both; used to merge damaged regions.
constexpr Rect unite(const Rect& a, const Rect& b) noexcept {
    if (a.empty()) return b;
    if (b.empty()) return a;
    const float x0 = std::min(a.x, b.x), y0 = std::min(a.y, b.y);
    const float x1 = std::max(a.x + a.w, b.x + b.w), y1 = std::max(a.y + a.h, b.y + b.h);
    return {x0, y0, x1 - x0, y1 - y0};
}

// | a c tx |
// | b d ty |
struct Affine2 {
    float a = 1, b = 0, c = 0, d = 1, tx = 0, ty = 0;

    static constexpr Affine2 translate(Vec2 t) noexcept { return {1, 0, 0, 1, t.x, t.y}; }
    static constexpr Affine2 scale(float sx, float sy) noexcept { return {sx, 0, 0, sy, 0, 0}; }
    static Affine2 rotate(float radians) noexcept {
        const float s = std::sin(radians), co = std::cos(radians);
        return {co, s, -s, co, 0, 0};
    }
    constexpr Vec2 apply(Vec2 p) const noexcept {
        return {a * p.x + c * p.y + tx, b * p.x + d * p.y + ty};
    }
    // (m * n).apply(p) == m.apply(n.apply(p))
    friend constexpr Affine2 operator*(const Affine2& m, const Affine2& n) noexcept {
        return {m.a * n.a + m.c * n.b,          m.b * n.a + m.d * n.b,
                m.a * n.c + m.c * n.d,          m.b * n.c + m.d * n.d,
                m.a * n.tx + m.c * n.ty + m.tx, m.b * n.tx + m.d * n.ty + m.ty};
    }
};

// Batch transform using SSE2 or NEON, with a scalar fallback. in == out is allowed.
TGF_API void transform_points(const Affine2& m, const Vec2* in, Vec2* out,
                              std::size_t count) noexcept;

} // namespace tgf
