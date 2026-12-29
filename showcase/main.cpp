// TGF showcase: foundation demo, then an interactive tour of the platform layer.
//   tgf_showcase            interactive; every input event is printed
//   tgf_showcase --smoke    draw a few frames hidden, then exit (used by CI)
//
// Keys in the main window:
//   M modal dialog    P popup at the cursor    B borderless window
//   E embedded child  O open-file dialog       T post from a worker thread
//   C copy text       V paste text             X show a sample error dialog
//   Esc quit
#include <chrono>
#include <cstdio>
#include <cstring>
#include <thread>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include "foundation_demo.h"
#include "tgf/diagnostics.h"
#include "tgf/platform.h"
#include "tgf/window.h"

namespace {

bool g_tour = false; // --tour: fixed positions so every window can be seen

void place(tgf::WindowDesc& desc, int x, int y) {
    if (!g_tour) return;
    desc.use_position = true;
    desc.x = x;
    desc.y = y;
}

struct App {
    tgf::Window main, cpu, modal, popup, borderless, child;
    std::thread worker;
};

void print_event(const char* window, const tgf::Event& e) {
    using T = tgf::EventType;
    std::printf("%-10s %-14s", window, tgf::event_name(e.type));
    if (e.type == T::KeyDown || e.type == T::KeyUp)
        std::printf(" key=%d scancode=0x%X mods=%d%s", e.key, static_cast<unsigned>(e.scancode),
                    e.mods, e.repeat ? " repeat" : "");
    else if (e.type == T::MouseMove || e.type == T::MouseDown || e.type == T::MouseUp ||
             e.type == T::Moved)
        std::printf(" x=%d y=%d button=%d", e.x, e.y, static_cast<int>(e.button));
    else if (e.type == T::Wheel)
        std::printf(" x=%.2f y=%.2f", static_cast<double>(e.wheel_x),
                    static_cast<double>(e.wheel_y));
    else if (e.type == T::Resized)
        std::printf(" %dx%d", e.width, e.height);
    else if (e.type == T::DpiChanged)
        std::printf(" scale=%.2f", static_cast<double>(e.scale));
    else if (e.type == T::PointerDown || e.type == T::PointerMove || e.type == T::PointerUp)
        std::printf(" %s x=%d y=%d pressure=%.2f tilt=%.0f,%.0f",
                    e.pointer == tgf::PointerType::Pen ? "pen" : "touch", e.x, e.y,
                    static_cast<double>(e.pressure), static_cast<double>(e.tilt_x),
                    static_cast<double>(e.tilt_y));
    if (e.text) std::printf(" \"%s\"", e.text);
    std::putchar('\n');
    std::fflush(stdout);
}

bool on_secondary(tgf::Window& window, const tgf::Event& event, void* user) {
    print_event(static_cast<const char*>(user), event);
    if (event.type == tgf::EventType::KeyDown && event.key == tgf::key::Escape) window.destroy();
    return false;
}

tgf::WindowDesc secondary(const wchar_t* title, const char* name, tgf::Color color) {
    tgf::WindowDesc desc;
    desc.title = title;
    desc.width = 420;
    desc.height = 260;
    desc.clear_color = color;
    desc.on_event = on_secondary;
    desc.user = const_cast<char*>(name);
    return desc;
}

tgf::Hit title_bar(tgf::Window&, int, int y, void*) {
    return y < 40 ? tgf::Hit::Caption : tgf::Hit::Client;
}

void command(App& app, int key) {
    switch (key) {
    case 'M': {
        auto desc = secondary(L"Modal dialog (Esc closes)", "modal", {90, 60, 120, 255});
        desc.owner = &app.main;
        desc.modal = true;
        place(desc, 290, 380);
        app.modal.create(desc);
        break;
    }
    case 'P': {
        int x = 0, y = 0;
        tgf::platform::cursor_position(x, y);
        auto desc = secondary(L"", "popup", {200, 140, 40, 255});
        desc.kind = tgf::WindowKind::Popup;
        desc.owner = &app.main;
        desc.width = 180;
        desc.height = 120;
        desc.use_position = true;
        desc.x = x;
        desc.y = y;
        place(desc, 700, 360);
        app.popup.create(desc); // click the main window to dismiss it
        break;
    }
    case 'B': {
        auto desc = secondary(L"Borderless: drag the top, resize at the edges", "borderless",
                              {40, 110, 90, 255});
        desc.kind = tgf::WindowKind::Borderless;
        desc.hit_test = title_bar;
        place(desc, 290, 380);
        app.borderless.create(desc);
        break;
    }
    case 'E': {
        auto desc = secondary(L"", "child", {170, 60, 60, 255});
        desc.kind = tgf::WindowKind::Child;
        desc.parent = app.main.native_handle();
        desc.x = 24;
        desc.y = 24;
        desc.width = 240;
        desc.height = 140;
        app.child.create(desc);
        break;
    }
    case 'O': {
        tgf::platform::FileDialog dialog;
        dialog.owner = &app.main;
        dialog.multiple = true;
        tgf::platform::file_dialog(
            dialog, [](const char* path, void*) { std::printf("chosen: %s\n", path); }, nullptr);
        break;
    }
    case 'T':
        if (app.worker.joinable()) app.worker.join();
        app.worker = std::thread([] {
            std::this_thread::sleep_for(std::chrono::seconds(1));
            tgf::platform::post(
                [](void*) { std::puts("task from a worker thread ran on the UI thread"); },
                nullptr);
        });
        break;
    case 'C': tgf::platform::set_clipboard_text("Hello from TGF"); break;
    case 'V':
        std::printf("clipboard: %s\n", tgf::platform::clipboard_text().c_str());
        break;
    case 'X': { // an embedded view without a host: a real, harmless error
        tgf::WindowDesc desc;
        desc.kind = tgf::WindowKind::Child;
        tgf::diag::reset(); // show it every time the key is pressed
        app.child.create(desc);
        break;
    }
    default: break;
    }
}

bool on_main(tgf::Window&, const tgf::Event& event, void* user) {
    auto& app = *static_cast<App*>(user);
    print_event("main", event);
    if (event.type == tgf::EventType::MouseDown) app.popup.destroy();
    if (event.type == tgf::EventType::CloseRequested) tgf::platform::quit();
    if (event.type == tgf::EventType::KeyDown && !event.repeat) {
        if (event.key == tgf::key::Escape)
            tgf::platform::quit();
        else
            command(app, event.key);
    }
    return false;
}

// One step every three seconds. The last one opens a dialog that stays open.
void tour_step(App& app, int step) {
    static constexpr const char* kNames[] = {"two-windows", "modal-dialog", "popup",
                                             "borderless",  "embedded-child",
                                             "clipboard-and-thread", "error-dialog"};
    std::printf("STEP %d %s\n", step, kNames[step]);
    std::fflush(stdout);
    app.modal.destroy();
    app.popup.destroy();
    app.borderless.destroy();
    switch (step) {
    case 1: command(app, 'M'); break;
    case 2: command(app, 'P'); break;
    case 3: command(app, 'B'); break;
    case 4: command(app, 'E'); break;
    case 5:
        command(app, 'C');
        command(app, 'V');
        command(app, 'T');
        break;
    case 6: command(app, 'X'); break;
    default: break;
    }
}

} // namespace

int main(int argc, char** argv) {
    const bool smoke = argc > 1 && std::strcmp(argv[1], "--smoke") == 0;
    g_tour = argc > 1 && std::strcmp(argv[1], "--tour") == 0;
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    if (smoke) tgf::diag::set_dialogs_enabled(false);
    tgf::log::open_file("tgf_showcase.log");
    run_foundation_demo();
    if (!tgf::platform::init()) return 1;

    App app;
    tgf::WindowDesc d3d;
    d3d.title = L"TGF - GPU (keys: M P B E O T C V X, Esc)";
    d3d.clear_color = {20, 115, 230, 255};
    d3d.backend = tgf::kGpuBackend;
    d3d.visible = !smoke;
    d3d.accept_drops = true;
    d3d.on_event = on_main;
    d3d.user = &app;

    tgf::WindowDesc cpu = secondary(L"TGF - CPU rasterizer", "cpu", {62, 62, 62, 255});
    cpu.backend = tgf::Backend::Cpu;
    cpu.visible = !smoke;
    cpu.accept_drops = true;

    if (g_tour) {
        d3d.width = 640;
        d3d.height = 400;
        place(d3d, 20, 70);
        cpu.width = 320;
        cpu.height = 220;
        place(cpu, 684, 70);
    }

    const bool main_ok = app.main.create(d3d);
    const bool cpu_ok = app.cpu.create(cpu);
    std::printf("gpu window: %s\ncpu window: %s\n",
                main_ok ? app.main.backend_name() : "FAILED",
                cpu_ok ? app.cpu.backend_name() : "FAILED");

    int result = main_ok && cpu_ok ? 0 : 1;
    if (smoke) {
        for (int i = 0; result == 0 && i < 10; ++i)
            if (!app.main.render() || !app.cpu.render() || !tgf::platform::poll()) result = 1;
        if (result == 0) std::puts("smoke test passed");
    } else {
        std::printf("refresh rate: %d Hz, scale: %.2f\n", app.main.refresh_rate(),
                    static_cast<double>(app.main.scale()));
        auto next = std::chrono::steady_clock::now();
        int step = 0;
        while (app.main.is_open() && tgf::platform::wait(g_tour ? 100 : -1)) {
            if (g_tour && step < 7 && std::chrono::steady_clock::now() >= next) {
                next += std::chrono::seconds(3);
                tour_step(app, step++);
            }
        }
    }

    if (app.worker.joinable()) app.worker.join();
    for (tgf::Window* w : {&app.child, &app.popup, &app.modal, &app.borderless, &app.cpu, &app.main})
        w->destroy();
    tgf::platform::shutdown();
    return result;
}
