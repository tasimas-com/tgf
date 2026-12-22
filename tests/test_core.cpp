#include <cmath>
#include <cstring>
#include <string>
#include <vector>

#include "test.h"
#include "tgf/color.h"
#include "tgf/core/log.h"
#include "tgf/core/profile.h"
#include "tgf/core/result.h"
#include "tgf/core/utf8.h"
#include "tgf/math/geometry.h"

static bool close(float a, float b) { return std::fabs(a - b) < 1e-3f; }

int main() {
    using namespace tgf;

    Result<int> good = 5;
    Result<int> bad = Error{ErrorCode::NotFound, "missing"};
    CHECK(good.ok() && good.value() == 5 && good.value_or(1) == 5);
    CHECK(!bad && bad.error().code == ErrorCode::NotFound && bad.value_or(1) == 1);

    std::string captured;
    log::set_sink([](log::Level, const char* m, void* u) { *static_cast<std::string*>(u) += m; },
                  &captured);
    log::write(log::Level::Debug, "hidden");
    log::write(log::Level::Info, "n=%d", 42);
    log::set_sink(nullptr, nullptr);
    CHECK(captured == "n=42");

    { profile::Zone zone("work"); }
    int events = 0;
    const auto visit = [](const profile::Event& e, void* u) {
        if (std::strcmp(e.name, "work") == 0) ++*static_cast<int*>(u);
    };
    profile::drain(visit, &events);
    profile::drain(visit, &events);
    CHECK(events == 1);

    const std::string_view text = "a\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80"; // a, e-acute, euro, emoji
    CHECK(utf8::validate(text) && utf8::count(text) == 4);
    for (const char32_t cp : {char32_t{0x41}, char32_t{0xE9}, char32_t{0x20AC}, char32_t{0x1F600}}) {
        char bytes[4];
        const std::size_t n = utf8::encode(cp, bytes);
        const utf8::Decoded d = utf8::decode({bytes, n}, 0);
        CHECK(d.valid && d.code_point == cp && d.length == n);
    }
    CHECK(!utf8::validate("\xC0\xAF"));     // overlong
    CHECK(!utf8::validate("\xED\xA0\x80")); // surrogate
    CHECK(!utf8::validate("\xE2\x82"));     // truncated
    CHECK(!utf8::validate("\x80"));         // stray continuation

    const Rect a{0, 0, 10, 10}, b{5, 5, 10, 10};
    CHECK((intersect(a, b) == Rect{5, 5, 5, 5}));
    CHECK((unite(a, b) == Rect{0, 0, 15, 15}));
    CHECK(intersect(a, Rect{20, 20, 1, 1}).empty());
    CHECK(a.contains({0, 0}) && !a.contains({10, 10}));

    const Affine2 m = Affine2::translate({3, 4}) * Affine2::rotate(0.5f) * Affine2::scale(2, 3);
    std::vector<Vec2> points, out(13);
    for (int i = 0; i < 13; ++i) points.push_back({static_cast<float>(i), static_cast<float>(-2 * i)});
    transform_points(m, points.data(), out.data(), points.size());
    for (std::size_t i = 0; i < points.size(); ++i) {
        const Vec2 e = m.apply(points[i]);
        CHECK(close(out[i].x, e.x) && close(out[i].y, e.y));
    }
    transform_points(m, points.data(), points.data(), points.size()); // in place
    CHECK(close(points[12].x, out[12].x));

    for (int v = 0; v < 256; ++v) {
        const auto x = static_cast<std::uint8_t>(v);
        CHECK(to_srgb(to_linear({x, x, x, x})).r == x);
    }
    TEST_MAIN_END;
}
