#pragma once
// Outline font built into the library, so dialogs use the same letters everywhere.
#include <cstdint>

namespace tgf::dialog {

struct Point {
    std::int16_t x, y; // font units (1000 per em), y up
};
struct Contour {
    std::uint32_t first;
    std::uint16_t count;
};
struct Glyph {
    std::uint16_t code, advance;
    std::uint16_t first_contour, contours;
};
struct Face {
    const Point* points;
    const Contour* contours;
    const Glyph* glyphs; // sorted by code
    int glyph_count;
};

extern const Face regular_face;
extern const Face bold_face;

} // namespace tgf::dialog
