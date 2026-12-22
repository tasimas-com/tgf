#pragma once
#include <cstddef>
#include <new>
#include <type_traits>
#include <utility>

#include "tgf/core/assert.h"
#include "tgf/core/memory.h"

namespace tgf {

// A vector that stores its first N elements inline. Growth can fail, so
// emplace_back returns nullptr instead of throwing.
template <class T, std::size_t N>
class SmallVector {
    static_assert(N > 0);
    static_assert(std::is_nothrow_move_constructible_v<T>);
    static_assert(std::is_nothrow_destructible_v<T>);

public:
    SmallVector() noexcept : data_(inline_data()) {}
    SmallVector(const SmallVector&) = delete;
    SmallVector& operator=(const SmallVector&) = delete;
    SmallVector(SmallVector&& other) noexcept : data_(inline_data()) { take(other); }
    SmallVector& operator=(SmallVector&& other) noexcept {
        if (this != &other) {
            release();
            take(other);
        }
        return *this;
    }
    ~SmallVector() { release(); }

    template <class... Args>
    T* emplace_back(Args&&... args) noexcept {
        static_assert(std::is_nothrow_constructible_v<T, Args...>);
        if (size_ < capacity_) return ::new (data_ + size_++) T(std::forward<Args>(args)...);
        const std::size_t capacity = capacity_ * 2;
        T* fresh = allocate(capacity);
        if (!fresh) return nullptr;
        // Construct first: the arguments may refer to an element of this vector.
        T* added = ::new (fresh + size_) T(std::forward<Args>(args)...);
        move_to(fresh, capacity);
        ++size_;
        return added;
    }

    bool reserve(std::size_t capacity) noexcept {
        if (capacity <= capacity_) return true;
        T* fresh = allocate(capacity);
        if (!fresh) return false;
        move_to(fresh, capacity);
        return true;
    }

    void pop_back() noexcept {
        TGF_ASSERT(size_ > 0);
        data_[--size_].~T();
    }
    void clear() noexcept {
        while (size_) pop_back();
    }

    T& operator[](std::size_t i) noexcept {
        TGF_ASSERT(i < size_);
        return data_[i];
    }
    const T& operator[](std::size_t i) const noexcept {
        TGF_ASSERT(i < size_);
        return data_[i];
    }
    T* begin() noexcept { return data_; }
    T* end() noexcept { return data_ + size_; }
    const T* begin() const noexcept { return data_; }
    const T* end() const noexcept { return data_ + size_; }
    std::size_t size() const noexcept { return size_; }
    std::size_t capacity() const noexcept { return capacity_; }
    bool empty() const noexcept { return size_ == 0; }
    bool is_inline() const noexcept { return data_ == inline_data(); }

private:
    T* inline_data() noexcept { return reinterpret_cast<T*>(inline_); }
    const T* inline_data() const noexcept { return reinterpret_cast<const T*>(inline_); }

    static T* allocate(std::size_t capacity) noexcept {
        if (capacity > static_cast<std::size_t>(-1) / sizeof(T)) return nullptr;
        return static_cast<T*>(
            mem::allocate(capacity * sizeof(T), alignof(T), mem::Tag::Containers));
    }
    void free_heap() noexcept {
        if (!is_inline())
            mem::deallocate(data_, capacity_ * sizeof(T), alignof(T), mem::Tag::Containers);
    }
    static void relocate(T* from, T* to, std::size_t count) noexcept {
        for (std::size_t i = 0; i < count; ++i) {
            ::new (to + i) T(std::move(from[i]));
            from[i].~T();
        }
    }
    void move_to(T* fresh, std::size_t capacity) noexcept {
        relocate(data_, fresh, size_);
        free_heap();
        data_ = fresh;
        capacity_ = capacity;
    }
    void release() noexcept {
        clear();
        free_heap();
        data_ = inline_data();
        capacity_ = N;
    }
    void take(SmallVector& other) noexcept {
        if (other.is_inline()) {
            relocate(other.data_, data_, other.size_);
        } else {
            data_ = other.data_;
            capacity_ = other.capacity_;
            other.data_ = other.inline_data();
            other.capacity_ = N;
        }
        size_ = other.size_;
        other.size_ = 0;
    }

    alignas(T) std::byte inline_[N * sizeof(T)];
    T* data_;
    std::size_t size_ = 0;
    std::size_t capacity_ = N;
};

} // namespace tgf
