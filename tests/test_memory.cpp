#include <cstdint>

#include "test.h"
#include "tgf/core/memory.h"

using namespace tgf::mem;

#ifdef _MSC_VER
#pragma warning(disable : 4324) // padding from alignas is the point of this test
#endif
struct alignas(64) Wide {
    int v;
};
struct Obj {
    int a;
    int b;
};

int main() {
    const std::size_t before = stats(Tag::App).live_bytes;
    {
        Arena arena(128, Tag::App);
        for (int round = 0; round < 3; ++round) {
            for (int i = 0; i < 100; ++i) {
                auto* w = arena.make<Wide>(Wide{i});
                CHECK(w && reinterpret_cast<std::uintptr_t>(w) % 64 == 0 && w->v == i);
            }
            CHECK(arena.allocate(5000) != nullptr); // larger than a block
            arena.reset();
        }
        const std::size_t warm = stats(Tag::App).total_allocations;
        for (int frame = 0; frame < 50; ++frame) {
            for (int i = 0; i < 100; ++i) CHECK(arena.make<Wide>(Wide{i}) != nullptr);
            CHECK(arena.allocate(5000) != nullptr);
            arena.reset();
        }
        CHECK(stats(Tag::App).total_allocations == warm); // steady state: no heap use
        CHECK(arena.allocate(static_cast<std::size_t>(-1)) == nullptr);
    }
    CHECK(stats(Tag::App).live_bytes == before);
    CHECK(stats(Tag::App).peak_bytes > 5000);

    {
        Pool<Obj, 4> pool(Tag::App);
        Obj* objects[20];
        for (int i = 0; i < 20; ++i) objects[i] = pool.create(Obj{i, -i});
        for (int i = 0; i < 20; ++i) CHECK(objects[i] && objects[i]->a == i);
        pool.destroy(objects[7]);
        CHECK(pool.create(Obj{99, 0}) == objects[7]); // slot reused
        for (Obj* o : objects) pool.destroy(o);
    }
    CHECK(stats(Tag::App).live_bytes == before);

    FrameAllocator frames;
    int* first = frames.current().make<int>(1);
    frames.next_frame();
    int* second = frames.current().make<int>(2);
    CHECK(first && second && *first == 1 && *second == 2);
    TEST_MAIN_END;
}
