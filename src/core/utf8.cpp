#include "tgf/core/utf8.h"

namespace tgf::utf8 {

Decoded decode(std::string_view text, std::size_t pos) noexcept {
    if (pos >= text.size()) return {kReplacement, 0, false};
    const auto byte = [&](std::size_t i) { return static_cast<unsigned char>(text[i]); };
    const unsigned char first = byte(pos);
    if (first < 0x80) return {first, 1, true};

    std::size_t length = 0;
    char32_t cp = 0, minimum = 0;
    if ((first & 0xE0) == 0xC0) {
        length = 2, cp = first & 0x1Fu, minimum = 0x80;
    } else if ((first & 0xF0) == 0xE0) {
        length = 3, cp = first & 0x0Fu, minimum = 0x800;
    } else if ((first & 0xF8) == 0xF0) {
        length = 4, cp = first & 0x07u, minimum = 0x10000;
    } else {
        return {kReplacement, 1, false};
    }
    for (std::size_t i = 1; i < length; ++i) {
        if (pos + i >= text.size() || (byte(pos + i) & 0xC0) != 0x80)
            return {kReplacement, i, false};
        cp = (cp << 6) | (byte(pos + i) & 0x3Fu);
    }
    if (cp < minimum || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF))
        return {kReplacement, length, false};
    return {cp, length, true};
}

std::size_t encode(char32_t cp, char (&out)[4]) noexcept {
    if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) cp = kReplacement;
    const auto put = [&](std::size_t i, char32_t v) { out[i] = static_cast<char>(v); };
    if (cp < 0x80) {
        put(0, cp);
        return 1;
    }
    if (cp < 0x800) {
        put(0, 0xC0 | (cp >> 6));
        put(1, 0x80 | (cp & 0x3F));
        return 2;
    }
    if (cp < 0x10000) {
        put(0, 0xE0 | (cp >> 12));
        put(1, 0x80 | ((cp >> 6) & 0x3F));
        put(2, 0x80 | (cp & 0x3F));
        return 3;
    }
    put(0, 0xF0 | (cp >> 18));
    put(1, 0x80 | ((cp >> 12) & 0x3F));
    put(2, 0x80 | ((cp >> 6) & 0x3F));
    put(3, 0x80 | (cp & 0x3F));
    return 4;
}

bool validate(std::string_view text) noexcept {
    for (std::size_t i = 0; i < text.size();) {
        const Decoded d = decode(text, i);
        if (!d.valid) return false;
        i += d.length;
    }
    return true;
}

std::size_t count(std::string_view text) noexcept {
    std::size_t n = 0;
    for (std::size_t i = 0; i < text.size(); ++n) i += decode(text, i).length;
    return n;
}

} // namespace tgf::utf8
