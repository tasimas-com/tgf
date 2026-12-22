#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <new>
#include <optional>
#include <type_traits>
#include <utility>

#include "tgf/core/memory.h"

namespace tgf {

// Open addressing with linear probing and backward-shift deletion (no tombstones).
// Pointers to values are invalidated by insert and erase.
template <class K, class V, class Hash = std::hash<K>>
class FlatHashMap {
    static_assert(std::is_nothrow_move_constructible_v<K>);
    static_assert(std::is_nothrow_move_constructible_v<V>);
    struct Entry {
        K key;
        V value;
    };
    using Slot = std::optional<Entry>;

public:
    FlatHashMap() = default;
    FlatHashMap(const FlatHashMap&) = delete;
    FlatHashMap& operator=(const FlatHashMap&) = delete;
    ~FlatHashMap() { destroy(slots_, capacity_); }

    // Returns the stored value, or nullptr if memory ran out.
    V* insert_or_assign(K key, V value) noexcept {
        if (V* found = find(key)) {
            found->~V();
            return ::new (found) V(std::move(value));
        }
        if ((size_ + 1) * 4 > capacity_ * 3 && !grow()) return nullptr;
        std::size_t i = home(key);
        while (slots_[i]) i = next(i);
        slots_[i].emplace(Entry{std::move(key), std::move(value)});
        ++size_;
        return &slots_[i]->value;
    }

    V* find(const K& key) noexcept {
        if (!capacity_) return nullptr;
        for (std::size_t i = home(key); slots_[i]; i = next(i))
            if (slots_[i]->key == key) return &slots_[i]->value;
        return nullptr;
    }

    bool erase(const K& key) noexcept {
        if (!capacity_) return false;
        std::size_t hole = home(key);
        while (slots_[hole] && !(slots_[hole]->key == key)) hole = next(hole);
        if (!slots_[hole]) return false;
        slots_[hole].reset();
        const std::size_t mask = capacity_ - 1;
        for (std::size_t i = next(hole); slots_[i]; i = next(i)) {
            // Move the entry back if the hole lies between its home and its slot.
            if (((i - home(slots_[i]->key)) & mask) >= ((i - hole) & mask)) {
                slots_[hole].emplace(std::move(*slots_[i]));
                slots_[i].reset();
                hole = i;
            }
        }
        --size_;
        return true;
    }

    std::size_t size() const noexcept { return size_; }

private:
    std::size_t home(const K& key) const noexcept {
        // std::hash is often the identity for integers, so mix the bits.
        std::uint64_t h = static_cast<std::uint64_t>(Hash{}(key));
        h ^= h >> 30;
        h *= 0xbf58476d1ce4e5b9ULL;
        h ^= h >> 27;
        h *= 0x94d049bb133111ebULL;
        h ^= h >> 31;
        return static_cast<std::size_t>(h) & (capacity_ - 1);
    }
    std::size_t next(std::size_t i) const noexcept { return (i + 1) & (capacity_ - 1); }

    bool grow() noexcept {
        const std::size_t capacity = capacity_ ? capacity_ * 2 : 16;
        auto* fresh = static_cast<Slot*>(
            mem::allocate(capacity * sizeof(Slot), alignof(Slot), mem::Tag::Containers));
        if (!fresh) return false;
        for (std::size_t i = 0; i < capacity; ++i) ::new (fresh + i) Slot();

        Slot* old = slots_;
        const std::size_t old_capacity = capacity_;
        slots_ = fresh;
        capacity_ = capacity;
        for (std::size_t i = 0; i < old_capacity; ++i) {
            if (!old[i]) continue;
            std::size_t j = home(old[i]->key);
            while (slots_[j]) j = next(j);
            slots_[j].emplace(std::move(*old[i]));
        }
        destroy(old, old_capacity);
        return true;
    }

    static void destroy(Slot* slots, std::size_t capacity) noexcept {
        if (!slots) return;
        for (std::size_t i = 0; i < capacity; ++i) slots[i].~Slot();
        mem::deallocate(slots, capacity * sizeof(Slot), alignof(Slot), mem::Tag::Containers);
    }

    Slot* slots_ = nullptr;
    std::size_t capacity_ = 0;
    std::size_t size_ = 0;
};

} // namespace tgf
