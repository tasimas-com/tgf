#include "tgf/core/memory.h"

#include <atomic>

#include "tgf/core/assert.h"

namespace tgf::mem {
namespace {

struct Counters {
    std::atomic<std::size_t> live{0}, peak{0}, total{0};
};
Counters g_counters[static_cast<std::size_t>(Tag::Count)];

Counters& counters(Tag tag) noexcept { return g_counters[static_cast<std::size_t>(tag)]; }

} // namespace

void* allocate(std::size_t size, std::size_t align, Tag tag) noexcept {
    TGF_ASSERT(align != 0 && (align & (align - 1)) == 0);
    void* p = ::operator new(size, std::align_val_t{align}, std::nothrow);
    if (!p) return nullptr;
    Counters& c = counters(tag);
    const std::size_t live = c.live.fetch_add(size, std::memory_order_relaxed) + size;
    std::size_t peak = c.peak.load(std::memory_order_relaxed);
    while (live > peak && !c.peak.compare_exchange_weak(peak, live, std::memory_order_relaxed)) {
    }
    c.total.fetch_add(1, std::memory_order_relaxed);
    return p;
}

void deallocate(void* ptr, std::size_t size, std::size_t align, Tag tag) noexcept {
    if (!ptr) return;
    counters(tag).live.fetch_sub(size, std::memory_order_relaxed);
    ::operator delete(ptr, std::align_val_t{align});
}

Stats stats(Tag tag) noexcept {
    const Counters& c = counters(tag);
    return {c.live.load(), c.peak.load(), c.total.load()};
}

struct Arena::Block {
    Block* next;
    std::size_t capacity;
    unsigned char* data() noexcept { return reinterpret_cast<unsigned char*>(this + 1); }
};

Arena::Arena(std::size_t block_size, Tag tag) noexcept
    : block_size_(block_size ? block_size : 1), tag_(tag) {}

Arena::~Arena() {
    while (first_) {
        Block* next = first_->next;
        deallocate(first_, sizeof(Block) + first_->capacity, alignof(std::max_align_t), tag_);
        first_ = next;
    }
}

void* Arena::allocate(std::size_t size, std::size_t align) noexcept {
    TGF_ASSERT(align != 0 && (align & (align - 1)) == 0);
    constexpr std::size_t kLimit = static_cast<std::size_t>(-1) / 4;
    if (size > kLimit || align > kLimit) return nullptr;

    // Try the current block, then any later block kept by reset().
    while (current_) {
        const auto base = reinterpret_cast<std::uintptr_t>(current_->data());
        const std::uintptr_t at = (base + offset_ + align - 1) & ~(std::uintptr_t{align} - 1);
        const std::size_t start = static_cast<std::size_t>(at - base);
        if (start <= current_->capacity && size <= current_->capacity - start) {
            offset_ = start + size;
            return current_->data() + start;
        }
        if (!current_->next) break;
        current_ = current_->next;
        offset_ = 0;
    }

    const std::size_t needed = size + align;
    const std::size_t capacity = needed > block_size_ ? needed : block_size_;
    void* raw = mem::allocate(sizeof(Block) + capacity, alignof(std::max_align_t), tag_);
    if (!raw) return nullptr;
    Block* block = ::new (raw) Block{nullptr, capacity};
    if (current_)
        current_->next = block;
    else
        first_ = block;
    current_ = block;
    offset_ = 0;
    return allocate(size, align);
}

void Arena::reset() noexcept {
    current_ = first_;
    offset_ = 0;
}

} // namespace tgf::mem
