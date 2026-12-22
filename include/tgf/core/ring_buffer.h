#pragma once
#include <atomic>
#include <cstddef>
#include <type_traits>

#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4324) // padding added by alignas is intended
#endif

namespace tgf {

// Lock-free queue for exactly one producer thread and one consumer thread,
// for example audio thread -> UI thread. Never blocks or allocates.
template <class T, std::size_t N>
class SpscRingBuffer {
    static_assert(N >= 2 && (N & (N - 1)) == 0, "N must be a power of two");
    static_assert(std::is_trivially_copyable_v<T>);

public:
    bool try_push(const T& item) noexcept { // producer only
        const std::size_t head = head_.load(std::memory_order_relaxed);
        if (head - tail_.load(std::memory_order_acquire) == N) return false;
        items_[head & (N - 1)] = item;
        head_.store(head + 1, std::memory_order_release);
        return true;
    }

    bool try_pop(T& item) noexcept { // consumer only
        const std::size_t tail = tail_.load(std::memory_order_relaxed);
        if (tail == head_.load(std::memory_order_acquire)) return false;
        item = items_[tail & (N - 1)];
        tail_.store(tail + 1, std::memory_order_release);
        return true;
    }

private:
    alignas(64) std::atomic<std::size_t> head_{0};
    alignas(64) std::atomic<std::size_t> tail_{0};
    alignas(64) T items_[N]{};
};

} // namespace tgf

#ifdef _MSC_VER
#pragma warning(pop)
#endif
