#include "test.h"
#include "tgf/framebuffer.h"

int main() {
    tgf::Framebuffer fb;
    fb.clear({1, 2, 3, 255}); // clearing an empty buffer is safe
    CHECK(!fb.resize(0, 10));
    CHECK(!fb.resize(10, -1));
    CHECK(!fb.resize(tgf::Framebuffer::kMaxSize + 1, 1));

    CHECK(fb.resize(64, 32));
    fb.clear({0x14, 0x73, 0xE6, 0xFF});
    for (int i = 0; i < 64 * 32; ++i) CHECK(fb.pixels()[i] == 0xFF1473E6u);

    const auto* before = fb.pixels();
    CHECK(fb.resize(16, 16));
    CHECK(fb.pixels() == before); // shrinking reuses memory

    TEST_MAIN_END;
}
