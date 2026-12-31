// tgf_doctor: checks on this computer that TGF works and prints every result.
//   tgf_doctor                  run all checks
//   tgf_doctor --report FILE    also copy the output to FILE
//   tgf_doctor --show-dialog    also provoke one harmless error to see the dialog
// Exit code 0 when nothing failed. A full log is written to tgf_doctor.log.
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>

#include "tgf/core/flat_hash_map.h"
#include "tgf/core/log.h"
#include "tgf/core/memory.h"
#include "tgf/core/utf8.h"
#include "tgf/diagnostics.h"
#include "tgf/framebuffer.h"
#include "tgf/math/geometry.h"
#ifdef TGF_HAS_WINDOWS
#include "tgf/platform.h"
#include "tgf/window.h"
#endif

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <sys/resource.h>
#include <unistd.h>
#endif
#include <cstdlib>

namespace {

std::FILE* g_report = nullptr;
std::string g_notes; // diagnostics raised during the current check
bool g_warned = false, g_errored = false;
int g_ok = 0, g_warnings = 0, g_failed = 0, g_skipped = 0;

void say(const char* format, ...) {
    char line[2048];
    va_list args;
    va_start(args, format);
    std::vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    std::fputs(line, stdout);
    std::fflush(stdout);
    if (g_report) std::fputs(line, g_report);
}

void on_diagnostic(const tgf::diag::Report& report, void*) {
    char text[1000];
    tgf::diag::format(report, text, sizeof(text));
    g_notes += text;
    g_notes += '\n';
    (report.entry->severity == tgf::diag::Severity::Error ? g_errored : g_warned) = true;
}

// The doctor prints reports itself; other log messages still reach the console.
void quiet_sink(tgf::log::Level level, const char* message, void*) {
    if (level < tgf::log::Level::Warning) std::fprintf(stderr, "[tgf] %s\n", message);
}

template <class F>
void check(const char* name, F&& body) {
    g_notes.clear();
    g_warned = g_errored = false;
    std::string info;
    bool passed = false;
    try {
        passed = body(info);
    } catch (...) {
        info = "the check threw an exception";
    }
    const char* tag = "[ OK ]";
    if (!passed || g_errored) {
        tag = "[FAIL]";
        ++g_failed;
    } else if (g_warned) {
        tag = "[WARN]";
        ++g_warnings;
    } else {
        ++g_ok;
    }
    say("%s %-28s %s\n", tag, name, info.c_str());
    if (!g_notes.empty()) say("%s", g_notes.c_str());
}

[[maybe_unused]] constexpr const char* kWindowChecks[] = {"platform start-up",     "window + CPU renderer",
                                         "window + GPU renderer", "clipboard round trip",
                                         "task from a worker thread", "idle CPU use"};

[[maybe_unused]] void skip(const char* name, const char* why) {
    ++g_skipped;
    say("[SKIP] %-28s %s\n", name, why);
}

#ifdef TGF_HAS_WINDOWS
double process_cpu_ms() {
#ifdef _WIN32
    FILETIME created, exited, kernel, user;
    GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user);
    const auto ms = [](FILETIME t) {
        return ((static_cast<unsigned long long>(t.dwHighDateTime) << 32) | t.dwLowDateTime) /
               10000.0;
    };
    return ms(kernel) + ms(user);
#else
    rusage usage{};
    getrusage(RUSAGE_SELF, &usage);
    const auto ms = [](timeval t) { return t.tv_sec * 1000.0 + t.tv_usec / 1000.0; };
    return ms(usage.ru_utime) + ms(usage.ru_stime);
#endif
}

bool check_window(tgf::Backend backend, std::string& info) {
    tgf::WindowDesc desc;
    desc.visible = false;
    desc.backend = backend;
    desc.width = 640;
    desc.height = 360;
    tgf::Window window;
    if (!window.create(desc) || !window.render()) return false;
    char text[128];
    std::snprintf(text, sizeof(text), "%s, scale %.2f, %d Hz", window.backend_name(),
                  static_cast<double>(window.scale()), window.refresh_rate());
    info = text;
    return true;
}

void window_checks() {
#if !defined(_WIN32) && !defined(__APPLE__)
    const char* display = std::getenv("DISPLAY");
    if ((!display || !*display) && access("/tmp/.X11-unix/X0", F_OK) != 0) {
        for (const char* name : kWindowChecks)
            skip(name, "no graphical session (server or plain terminal)");
        return;
    }
#endif
    bool ready = false;
    check("platform start-up", [&](std::string&) { return ready = tgf::platform::init(); });
    if (!ready) return;
    check("window + CPU renderer",
          [](std::string& info) { return check_window(tgf::Backend::Cpu, info); });
    check("window + GPU renderer",
          [](std::string& info) { return check_window(tgf::kGpuBackend, info); });
    check("clipboard round trip", [](std::string& info) {
        const std::string before = tgf::platform::clipboard_text();
        const bool ok = tgf::platform::set_clipboard_text("tgf-doctor") &&
                        tgf::platform::clipboard_text() == "tgf-doctor";
        if (!before.empty()) tgf::platform::set_clipboard_text(before.c_str());
        info = before.empty() ? "" : "your clipboard text was restored";
        return ok;
    });
    check("task from a worker thread", [](std::string&) {
        static bool ran = false;
        std::thread worker(
            [] { tgf::platform::post([](void*) { ran = true; }, nullptr); });
        worker.join();
        for (int i = 0; i < 100 && !ran; ++i) tgf::platform::wait(20);
        return ran;
    });
    check("idle CPU use", [](std::string& info) {
        using Clock = std::chrono::steady_clock;
        for (int i = 0; i < 5; ++i) tgf::platform::wait(50);
        const double cpu = process_cpu_ms();
        const auto start = Clock::now();
        while (Clock::now() - start < std::chrono::seconds(1)) tgf::platform::wait(100);
        const double used = process_cpu_ms() - cpu;
        char text[64];
        std::snprintf(text, sizeof(text), "%.1f ms of CPU per idle second", used);
        info = text;
        return used < 250;
    });
}
#endif

} // namespace

int main(int argc, char** argv) {
    bool show_dialog = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--show-dialog") == 0) show_dialog = true;
        if (std::strcmp(argv[i], "--report") == 0 && i + 1 < argc) {
            g_report = std::fopen(argv[++i], "w");
            if (!g_report) std::printf("cannot write the report file %s\n", argv[i]);
        }
    }
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    tgf::diag::set_dialogs_enabled(false); // results go to the console
    tgf::diag::set_handler(on_diagnostic, nullptr);
    tgf::log::set_sink(quiet_sink, nullptr);

#if defined(_WIN32)
    const char* system = "Windows";
#elif defined(__APPLE__)
    const char* system = "macOS";
#else
    const char* system = "Linux";
#endif
    say("TGF doctor on %s, %u logical processors\n\n", system,
        std::thread::hardware_concurrency());

    check("log file", [](std::string& info) {
        info = "tgf_doctor.log";
        return tgf::log::open_file("tgf_doctor.log");
    });
    check("memory allocator", [](std::string&) {
        tgf::mem::Arena arena;
        for (int i = 0; i < 100000; ++i)
            if (!arena.allocate(32)) return false;
        return true;
    });
    check("containers", [](std::string&) {
        tgf::FlatHashMap<int, int> map;
        for (int i = 0; i < 10000; ++i) map.insert_or_assign(i, i * 2);
        const int* value = map.find(4321);
        return value && *value == 8642;
    });
    check("UTF-8 text", [](std::string&) {
        return tgf::utf8::count("\xD9\x85\xD8\xB1\xD8\xAD\xD8\xA8\xD8\xA7") == 5;
    });
    check("math", [](std::string&) {
        const tgf::Vec2 p = tgf::Affine2::translate({10, 20}).apply({1, 2});
        return p.x == 11 && p.y == 22;
    });
    check("CPU rasterizer 1080p", [](std::string& info) {
        tgf::Framebuffer fb;
        if (!fb.resize(1920, 1080)) return false;
        const auto start = std::chrono::steady_clock::now();
        for (int i = 0; i < 20; ++i) fb.clear({1, 2, 3, 255});
        const std::chrono::duration<double, std::milli> ms =
            std::chrono::steady_clock::now() - start;
        char text[64];
        std::snprintf(text, sizeof(text), "%.2f ms per clear", ms.count() / 20);
        info = text;
        return fb.pixels()[0] == tgf::pack_bgra({1, 2, 3, 255});
    });

#ifdef TGF_HAS_WINDOWS
    window_checks();
#else
    for (const char* name : kWindowChecks)
        skip(name, "built without windows: install libx11-dev and build again");
#endif

    if (show_dialog) {
#ifdef TGF_HAS_WINDOWS
        say("\nShowing a sample error dialog (an embedded view without a host)...\n");
        g_notes.clear();
        tgf::diag::set_dialogs_enabled(true);
        tgf::diag::reset();
        tgf::WindowDesc desc;
        desc.kind = tgf::WindowKind::Child;
        tgf::Window window;
        window.create(desc);
        tgf::platform::poll();
        say("%s", g_notes.c_str());
#else
        say("\nDialogs need a build with windows.\n");
#endif
    }

    say("\n%d passed, %d warnings, %d failed, %d skipped\n", g_ok, g_warnings, g_failed,
        g_skipped);
    say("%s\n", g_failed ? "RESULT: PROBLEMS FOUND (send this output to the developers)"
                         : "RESULT: TGF works on this computer");
#ifdef TGF_HAS_WINDOWS
    tgf::platform::shutdown();
#endif
    tgf::log::open_file(nullptr);
    if (g_report) std::fclose(g_report);
#ifdef _WIN32
    DWORD processes[2];
    if (GetConsoleProcessList(processes, 2) == 1) { // started by double click
        std::puts("Press Enter to close.");
        std::getchar();
    }
#endif
    return g_failed ? 1 : 0;
}
