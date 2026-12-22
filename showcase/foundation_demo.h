#pragma once
// Console tour of the Phase 0 foundation.
#include <cstdio>

#include "tgf/core/flat_hash_map.h"
#include "tgf/core/handle_map.h"
#include "tgf/core/log.h"
#include "tgf/core/memory.h"
#include "tgf/core/profile.h"
#include "tgf/core/utf8.h"
#include "tgf/math/geometry.h"

inline void run_foundation_demo() {
    const std::uint64_t start = tgf::profile::now_ns();

    tgf::mem::FrameAllocator frames;
    for (int frame = 0; frame < 3; ++frame) {
        frames.next_frame();
        for (int i = 0; i < 1000; ++i) frames.current().make<tgf::Vec2>();
    }

    tgf::HandleMap<int> elements;
    const tgf::Handle button = elements.insert(1);
    elements.erase(button);

    tgf::FlatHashMap<int, int> styles;
    for (int i = 0; i < 1000; ++i) styles.insert_or_assign(i, i * i);

    const tgf::Vec2 moved = tgf::Affine2::translate({10, 20}).apply({1, 2});

    std::printf("frame allocator: 3000 objects, %zu bytes reserved\n",
                tgf::mem::stats(tgf::mem::Tag::Core).live_bytes);
    std::printf("handle map:      stale handle detected: %s\n", elements.get(button) ? "no" : "yes");
    std::printf("hash map:        %zu entries, styles[30] = %d\n", styles.size(), *styles.find(30));
    std::printf("utf-8:           %zu code points in the Arabic word\n",
                tgf::utf8::count("\xD9\x85\xD8\xB1\xD8\xAD\xD8\xA8\xD8\xA7"));
    std::printf("math:            (1,2) moved to (%g,%g)\n", static_cast<double>(moved.x),
                static_cast<double>(moved.y));
    tgf::log::write(tgf::log::Level::Info, "foundation demo took %.3f ms",
                    static_cast<double>(tgf::profile::now_ns() - start) / 1e6);
}
