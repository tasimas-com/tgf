#pragma once
#include <utility>
#include <variant>

#include "tgf/core/assert.h"

namespace tgf {

enum class ErrorCode { InvalidArgument, OutOfMemory, NotFound, Unsupported, Platform };

struct Error {
    ErrorCode code;
    const char* message; // must point to static storage
};

// A value or an Error. TGF never throws across its public API.
template <class T>
class [[nodiscard]] Result {
public:
    Result(T value) : data_(std::in_place_index<0>, std::move(value)) {}
    Result(Error error) : data_(std::in_place_index<1>, error) {}

    bool ok() const noexcept { return data_.index() == 0; }
    explicit operator bool() const noexcept { return ok(); }

    T& value() noexcept {
        TGF_ASSERT(ok());
        return *std::get_if<0>(&data_);
    }
    const Error& error() const noexcept {
        TGF_ASSERT(!ok());
        return *std::get_if<1>(&data_);
    }
    T value_or(T fallback) const {
        return ok() ? *std::get_if<0>(&data_) : std::move(fallback);
    }

private:
    std::variant<T, Error> data_;
};

} // namespace tgf
