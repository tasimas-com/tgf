// TGF showcase, Phase 0: foundation demo, then two windows, one per backend.
//   tgf_showcase            open both windows until you close them
//   tgf_showcase --smoke    draw a few frames hidden, then exit (used by CI)
#include <cstdio>
#include <cstring>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "foundation_demo.h"
#include "tgf/window.h"

int main(int argc, char** argv) {
    const bool smoke = argc > 1 && std::strcmp(argv[1], "--smoke") == 0;

    run_foundation_demo();

    tgf::WindowDesc d3d;
    d3d.title = L"TGF - Direct3D 11";
    d3d.clear_color = {20, 115, 230, 255};
    d3d.backend = tgf::Backend::D3D11;
    d3d.visible = !smoke;

    tgf::WindowDesc cpu;
    cpu.title = L"TGF - CPU rasterizer";
    cpu.clear_color = {62, 62, 62, 255};
    cpu.backend = tgf::Backend::Cpu;
    cpu.visible = !smoke;

    tgf::Window a, b;
    const bool a_ok = a.create(d3d);
    const bool b_ok = b.create(cpu);
    std::printf("d3d11 window: %s\ncpu window:   %s\n", a_ok ? a.backend_name() : "FAILED",
                b_ok ? b.backend_name() : "FAILED");

    if (smoke) {
        if (!a_ok || !b_ok) return 1;
        for (int i = 0; i < 10; ++i) {
            if (!a.render() || !b.render() || !a.poll() || !b.poll()) return 1;
        }
        std::puts("smoke test passed");
        return 0;
    }

    // Both windows share this thread's message queue.
    while (a.is_open() || b.is_open()) {
        WaitMessage();
        a.poll();
        b.poll();
    }
    return a_ok || b_ok ? 0 : 1;
}
