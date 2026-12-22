#pragma once
#include <cstdint>

#include "tgf/export.h"

namespace tgf::profile {

struct Event {
    const char* name; // static storage
    std::uint64_t start_ns;
    std::uint64_t duration_ns;
};

TGF_API std::uint64_t now_ns() noexcept;
// Each thread keeps its latest 1024 events.
TGF_API void record(const Event& event) noexcept;
// Visits and removes the calling thread's events, oldest first.
TGF_API void drain(void (*visit)(const Event&, void*), void* user) noexcept;

class Zone {
public:
    explicit Zone(const char* name) noexcept : name_(name), start_(now_ns()) {}
    ~Zone() { record({name_, start_, now_ns() - start_}); }
    Zone(const Zone&) = delete;
    Zone& operator=(const Zone&) = delete;

private:
    const char* name_;
    std::uint64_t start_;
};

} // namespace tgf::profile

#define TGF_CONCAT_(a, b) a##b
#define TGF_CONCAT(a, b) TGF_CONCAT_(a, b)
#if defined(TGF_ENABLE_PROFILING)
#  define TGF_ZONE(name) ::tgf::profile::Zone TGF_CONCAT(tgf_zone_, __LINE__)(name)
#else
#  define TGF_ZONE(name) static_cast<void>(0)
#endif
