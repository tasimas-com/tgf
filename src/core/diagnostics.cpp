#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstddef>
#include <cstdio>
#include <cstdlib>

#include "tgf/core/assert.h"
#include "tgf/core/log.h"
#include "tgf/core/profile.h"

namespace tgf {

void assert_fail(const char* expr, const char* file, int line) noexcept {
    std::fprintf(stderr, "TGF assertion failed: %s (%s:%d)\n", expr, file, line);
    std::fflush(stderr);
    std::abort();
}

namespace log {
namespace {

void default_sink(Level level, const char* message, void*) {
    static constexpr const char* kNames[] = {"debug", "info", "warning", "error", "off"};
    std::fprintf(stderr, "[tgf %s] %s\n", kNames[static_cast<int>(level)], message);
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

void write(Level level, const char* format, ...) noexcept {
    if (level >= Level::Off || level < g_level.load(std::memory_order_relaxed)) return;
    char buffer[1024];
    va_list args;
    va_start(args, format);
    const int n = std::vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    if (n >= 0) g_sink.load()(level, buffer, g_user.load());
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
