#pragma once
#include <cstddef>
#include <string_view>

#include "tgf/export.h"

// TGF strings are UTF-8 everywhere; these functions read and write code points.
namespace tgf::utf8 {

constexpr char32_t kReplacement = 0xFFFD;

struct Decoded {
    char32_t code_point;
    std::size_t length; // bytes consumed, at least 1 when pos < text.size()
    bool valid;
};

// Rejects overlong forms, surrogates and values above U+10FFFF.
TGF_API Decoded decode(std::string_view text, std::size_t pos) noexcept;
// Writes up to 4 bytes and returns the count. Invalid input becomes U+FFFD.
TGF_API std::size_t encode(char32_t code_point, char (&out)[4]) noexcept;
TGF_API bool validate(std::string_view text) noexcept;
TGF_API std::size_t count(std::string_view text) noexcept;

} // namespace tgf::utf8
