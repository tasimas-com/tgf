// Prints one JSON object with the Phase 0 metrics.
//   tgf_bench           use all cores
//   tgf_bench --weak    pin to 2 logical cores (a rough stand-in for an old CPU)
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <vector>

#include "tgf/core/flat_hash_map.h"
#include "tgf/core/memory.h"
#include "tgf/diagnostics.h"
#include "tgf/framebuffer.h"
#include "tgf/math/geometry.h"
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <psapi.h>
#endif
#ifdef TGF_HAS_WINDOWS
#include "tgf/window.h"
#endif

using Clock = std::chrono::steady_clock;

static double ms_since(Clock::time_point t) {
    return std::chrono::duration<double, std::milli>(Clock::now() - t).count();
}

template <class F>
static double median_ms(int runs, F&& f) {
    std::vector<double> samples(static_cast<std::size_t>(runs));
    for (auto& s : samples) {
        const auto t = Clock::now();
        f();
        s = ms_since(t);
    }
    std::sort(samples.begin(), samples.end());
    return samples[samples.size() / 2];
}

int main(int argc, char** argv) {
    const bool weak = argc > 1 && std::strcmp(argv[1], "--weak") == 0;
#ifdef _WIN32
    if (weak) SetProcessAffinityMask(GetCurrentProcess(), 0x3);
#endif

    tgf::diag::set_dialogs_enabled(false);
    tgf::Framebuffer fb;
    if (!fb.resize(1920, 1080)) return 1;
    unsigned checksum = 0;
    const double clear = median_ms(200, [&] {
        fb.clear({30, 30, 30, 255});
        checksum += fb.pixels()[0];
    });
    std::printf("{\"weak\": %s, \"cpu_clear_1080p_ms\": %.3f", weak ? "true" : "false", clear);

    tgf::mem::Arena arena;
    const double arena_ms = median_ms(100, [&] {
        arena.reset();
        for (int i = 0; i < 100000; ++i) checksum += arena.allocate(16) ? 1u : 0u;
    });
    tgf::FlatHashMap<int, int> map;
    for (int i = 0; i < 10000; ++i) map.insert_or_assign(i, i);
    const double lookup_ms = median_ms(100, [&] {
        for (int i = 0; i < 100000; ++i) checksum += static_cast<unsigned>(*map.find(i % 10000));
    });
    std::vector<tgf::Vec2> points(100000, tgf::Vec2{1, 2});
    const auto matrix = tgf::Affine2::rotate(0.001f);
    const double transform_ms = median_ms(100, [&] {
        tgf::transform_points(matrix, points.data(), points.data(), points.size());
    });
    checksum += points[0].x != 0;
    std::printf(", \"arena_100k_allocs_ms\": %.3f, \"hash_100k_lookups_ms\": %.3f"
                ", \"transform_100k_points_ms\": %.3f", arena_ms, lookup_ms, transform_ms);

#ifdef TGF_HAS_WINDOWS
    const tgf::Backend backends[] = {tgf::Backend::Cpu, tgf::kGpuBackend};
    const char* keys[] = {"cpu", tgf::kGpuBackend == tgf::Backend::Metal   ? "metal"
                                 : tgf::kGpuBackend == tgf::Backend::D3D11 ? "d3d11"
                                                                           : "opengl"};
    for (int i = 0; i < 2; ++i) {
        tgf::WindowDesc desc;
        desc.backend = backends[i];
        desc.visible = false;
        tgf::Window window;
        const auto start = Clock::now();
        if (!window.create(desc) || !window.render()) {
            std::puts("}"); // no display: the other numbers are still valid
            return 0;
        }
        std::printf(", \"%s_first_frame_ms\": %.3f", keys[i], ms_since(start));
    }
#endif
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS_EX mem{};
    if (GetProcessMemoryInfo(GetCurrentProcess(),
                             reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&mem), sizeof(mem)))
        std::printf(", \"peak_working_set_mb\": %.2f",
                    static_cast<double>(mem.PeakWorkingSetSize) / (1024.0 * 1024.0));
#endif
    std::puts("}");
    return checksum ? 0 : 1;
}
