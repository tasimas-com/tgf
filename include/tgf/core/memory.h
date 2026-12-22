#pragma once
#include <cstddef>
#include <cstdint>
#include <new>
#include <type_traits>
#include <utility>

#include "tgf/export.h"

namespace tgf::mem {

enum class Tag : std::uint8_t { Core, Containers, Platform, Render, Text, Ui, App, Count };

struct Stats {
    std::size_t live_bytes;
    std::size_t peak_bytes;
    std::size_t total_allocations; // never decreases: use it to prove a frame allocates nothing
};

// Returns nullptr on failure. `align` must be a power of two.
TGF_API void* allocate(std::size_t size, std::size_t align, Tag tag) noexcept;
// Pass the same size, align and tag that were used to allocate.
TGF_API void deallocate(void* ptr, std::size_t size, std::size_t align, Tag tag) noexcept;
TGF_API Stats stats(Tag tag) noexcept;

// Linear allocator. Nothing is destroyed individually; reset() keeps the blocks,
// so a warmed-up arena never touches the heap again. Not thread safe.
class TGF_API Arena {
public:
    explicit Arena(std::size_t block_size = 64 * 1024, Tag tag = Tag::Core) noexcept;
    ~Arena();
    Arena(const Arena&) = delete;
    Arena& operator=(const Arena&) = delete;

    void* allocate(std::size_t size, std::size_t align = alignof(std::max_align_t)) noexcept;
    void reset() noexcept;

    template <class T, class... Args>
    T* make(Args&&... args) noexcept {
        static_assert(std::is_trivially_destructible_v<T>, "Arena never runs destructors");
        static_assert(std::is_nothrow_constructible_v<T, Args...>);
        void* p = allocate(sizeof(T), alignof(T));
        return p ? ::new (p) T(std::forward<Args>(args)...) : nullptr;
    }

private:
    struct Block;
    Block* first_ = nullptr;
    Block* current_ = nullptr;
    std::size_t offset_ = 0;
    std::size_t block_size_;
    Tag tag_;
};

// Two arenas used in turn: data from the previous frame stays valid for one more frame.
class TGF_API FrameAllocator {
public:
    Arena& current() noexcept { return index_ ? b_ : a_; }
    void next_frame() noexcept {
        index_ = !index_;
        current().reset();
    }

private:
    Arena a_;
    Arena b_;
    bool index_ = false;
};

// Fixed-size object pool with O(1) create and destroy. Not thread safe.
// Destroy every object before the pool itself is destroyed.
template <class T, std::size_t PerChunk = 64>
class Pool {
    static_assert(PerChunk > 0);
    union Slot {
        Slot* next;
        alignas(T) std::byte storage[sizeof(T)];
    };
    struct Chunk {
        Chunk* next;
        Slot slots[PerChunk];
    };

public:
    explicit Pool(Tag tag = Tag::Core) noexcept : tag_(tag) {}
    Pool(const Pool&) = delete;
    Pool& operator=(const Pool&) = delete;
    ~Pool() {
        while (chunks_) {
            Chunk* next = chunks_->next;
            deallocate(chunks_, sizeof(Chunk), alignof(Chunk), tag_);
            chunks_ = next;
        }
    }

    template <class... Args>
    T* create(Args&&... args) noexcept {
        static_assert(std::is_nothrow_constructible_v<T, Args...>);
        if (!free_ && !grow()) return nullptr;
        Slot* slot = free_;
        free_ = slot->next;
        return ::new (static_cast<void*>(slot->storage)) T(std::forward<Args>(args)...);
    }

    void destroy(T* object) noexcept {
        if (!object) return;
        object->~T();
        Slot* slot = reinterpret_cast<Slot*>(object);
        slot->next = free_;
        free_ = slot;
    }

private:
    bool grow() noexcept {
        void* p = allocate(sizeof(Chunk), alignof(Chunk), tag_);
        if (!p) return false;
        Chunk* chunk = ::new (p) Chunk;
        chunk->next = chunks_;
        chunks_ = chunk;
        for (std::size_t i = PerChunk; i-- > 0;) {
            chunk->slots[i].next = free_;
            free_ = &chunk->slots[i];
        }
        return true;
    }

    Chunk* chunks_ = nullptr;
    Slot* free_ = nullptr;
    Tag tag_;
};

} // namespace tgf::mem
