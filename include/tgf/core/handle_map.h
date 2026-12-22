#pragma once
#include <cstdint>
#include <optional>
#include <utility>

#include "tgf/core/small_vector.h"

namespace tgf {

struct Handle {
    std::uint32_t index = 0;
    std::uint32_t generation = 0; // 0 is never issued, so a default Handle is invalid
    bool valid() const noexcept { return generation != 0; }
};

// Stable handles that detect use after erase. The UI element tree builds on this.
// Pointers returned by get() are invalidated by insert.
template <class T>
class HandleMap {
    static constexpr std::uint32_t kNone = 0xFFFFFFFFu;
    struct Slot {
        std::optional<T> value;
        std::uint32_t generation = 1;
        std::uint32_t next_free = kNone;
    };

public:
    Handle insert(T value) noexcept {
        std::uint32_t index = free_;
        if (index != kNone) {
            free_ = slots_[index].next_free;
        } else {
            if (slots_.size() >= kNone || !slots_.emplace_back()) return {};
            index = static_cast<std::uint32_t>(slots_.size() - 1);
        }
        slots_[index].value.emplace(std::move(value));
        ++size_;
        return {index, slots_[index].generation};
    }

    T* get(Handle h) noexcept {
        if (h.index >= slots_.size()) return nullptr;
        Slot& slot = slots_[h.index];
        return slot.generation == h.generation && slot.value ? &*slot.value : nullptr;
    }

    bool erase(Handle h) noexcept {
        if (!get(h)) return false;
        Slot& slot = slots_[h.index];
        slot.value.reset();
        --size_;
        // A slot that has used every generation is retired, never reused.
        if (++slot.generation != 0) {
            slot.next_free = free_;
            free_ = h.index;
        }
        return true;
    }

    std::size_t size() const noexcept { return size_; }

private:
    SmallVector<Slot, 1> slots_;
    std::uint32_t free_ = kNone;
    std::size_t size_ = 0;
};

} // namespace tgf
