#include <atomic>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <mutex>
#include <cstdarg>
#include <cstddef>
#include <cstdio>
#include <cstdlib>

#include "tgf/core/assert.h"
#include "tgf/core/log.h"
#include "tgf/core/profile.h"
#include "tgf/diagnostics.h"

namespace tgf {

void assert_fail(const char* expr, const char* file, int line) noexcept {
    std::fprintf(stderr, "TGF assertion failed: %s (%s:%d)\n", expr, file, line);
    std::fflush(stderr);
    diag::report(diag::Code::InternalAssertion, file, line, "%s", expr);
    std::abort();
}

namespace log {
namespace {

constexpr const char* kNames[] = {"debug", "info", "warning", "error", "off"};

void default_sink(Level level, const char* message, void*) {
    std::fprintf(stderr, "[tgf %s] %s\n", kNames[static_cast<int>(level)], message);
    std::fflush(stderr);
}

std::mutex g_file_mutex;
std::FILE* g_file = nullptr;

std::FILE* open_append(const std::filesystem::path& path) noexcept {
#ifdef _WIN32
    std::FILE* file = nullptr;
    return _wfopen_s(&file, path.c_str(), L"ab") == 0 ? file : nullptr;
#else
    return std::fopen(path.c_str(), "ab");
#endif
}

void write_file(Level level, const char* message) noexcept {
    const std::lock_guard lock(g_file_mutex);
    if (!g_file) return;
    const std::time_t now = std::time(nullptr);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    char stamp[32];
    std::strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", &local);
    std::fprintf(g_file, "%s [%s] %s\n", stamp, kNames[static_cast<int>(level)], message);
    std::fflush(g_file); // keep the last lines if the program crashes
}

std::atomic<Level> g_level{Level::Info};
std::atomic<Sink> g_sink{default_sink};
std::atomic<void*> g_user{nullptr};

} // namespace

void set_level(Level minimum) noexcept { g_level.store(minimum); }

void set_sink(Sink sink, void* user) noexcept {
    g_user.store(user);
    g_sink.store(sink ? sink : default_sink);
}

bool open_file(const char* utf8_path) noexcept {
    std::FILE* file = nullptr;
    if (utf8_path) {
        try { // std::filesystem may throw on allocation or bad input
            const std::filesystem::path path(reinterpret_cast<const char8_t*>(utf8_path));
            file = open_append(path);
            if (!file) // repair: keep logging in the temporary folder
                file = open_append(std::filesystem::temp_directory_path() / "tgf.log");
        } catch (...) {
            file = nullptr;
        }
    }
    {
        const std::lock_guard lock(g_file_mutex);
        if (g_file) std::fclose(g_file);
        g_file = file;
    }
    if (utf8_path && !file) TGF_REPORT(LogFileUnavailable, "%s", utf8_path);
    return !utf8_path || file != nullptr;
}

void write(Level level, const char* format, ...) noexcept {
    if (level >= Level::Off || level < g_level.load(std::memory_order_relaxed)) return;
    char buffer[1200];
    va_list args;
    va_start(args, format);
    const int n = std::vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    if (n < 0) return;
    write_file(level, buffer);
    g_sink.load()(level, buffer, g_user.load());
}

} // namespace log

namespace profile {
namespace {

constexpr std::size_t kCapacity = 1024;
struct ThreadEvents {
    Event items[kCapacity];
    std::size_t next = 0;
    std::size_t size = 0;
};
thread_local ThreadEvents t_events;

} // namespace

std::uint64_t now_ns() noexcept {
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch())
            .count());
}

void record(const Event& event) noexcept {
    ThreadEvents& t = t_events;
    t.items[t.next] = event;
    t.next = (t.next + 1) % kCapacity;
    if (t.size < kCapacity) ++t.size;
}

void drain(void (*visit)(const Event&, void*), void* user) noexcept {
    ThreadEvents& t = t_events;
    std::size_t i = (t.next + kCapacity - t.size) % kCapacity;
    for (; t.size > 0; --t.size, i = (i + 1) % kCapacity) visit(t.items[i], user);
}

} // namespace profile
} // namespace tgf
