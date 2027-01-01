// The message box, without any window: layout, input and exact pixels.
// `tgf_test_dialog --save DIR` also writes the pictures as PPM files.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "dialog/dialog.h"

using tgf::dialog::Action;
using tgf::dialog::Dialog;
using tgf::dialog::Key;

#define CHECK(x)                                                          \
    do {                                                                  \
        if (!(x)) {                                                       \
            std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x);     \
            std::exit(1);                                                 \
        }                                                                 \
    } while (0)

namespace {

tgf::diag::Report report(tgf::diag::Code code, const char* detail) {
    return {code, &tgf::diag::describe(code), detail, "src/window.cpp", 42};
}

unsigned long long hash(const std::vector<std::uint32_t>& pixels) {
    unsigned long long h = 1469598103934665603ull;
    for (const std::uint32_t p : pixels) h = (h ^ p) * 1099511628211ull;
    return h;
}

void save(const Dialog& d, const std::vector<std::uint32_t>& pixels, const std::string& path) {
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    std::fprintf(f, "P6 %d %d 255\n", d.width(), d.height());
    for (const std::uint32_t p : pixels) {
        const unsigned char rgb[3] = {static_cast<unsigned char>(p >> 16),
                                      static_cast<unsigned char>(p >> 8),
                                      static_cast<unsigned char>(p)};
        std::fwrite(rgb, 1, 3, f);
    }
    std::fclose(f);
}

void test_input() {
    Dialog d(report(tgf::diag::Code::HostWindowMissing, "parent window 0x0"), 100);
    d.paint();
    const auto close = d.close_button(), copy = d.copy_button(), cross = d.close_cross();
    CHECK(close.x + close.w <= d.width() && close.y + close.h < d.height());
    CHECK(d.mouse_move(close.x + 5, close.y + 5) == Action::Repaint);
    CHECK(d.mouse_down(close.x + 5, close.y + 5) == Action::Repaint);
    CHECK(d.mouse_up(close.x + 5, close.y + 5) == Action::Close);
    d.mouse_down(close.x + 5, close.y + 5);
    CHECK(d.mouse_up(1, d.height() - 2) == Action::Repaint); // dragged away
    d.mouse_down(copy.x + 5, copy.y + 5);
    CHECK(d.mouse_up(copy.x + 5, copy.y + 5) == Action::Copy);
    d.mouse_down(cross.x + 5, cross.y + 5);
    CHECK(d.mouse_up(cross.x + 5, cross.y + 5) == Action::Close);
    CHECK(d.mouse_down(40, 10) == Action::Drag);
    CHECK(d.key(Key::Escape) == Action::Close);
    CHECK(d.key(Key::Enter) == Action::Close);
    d.key(Key::Tab);
    d.key(Key::Tab);
    CHECK(d.key(Key::Enter) == Action::Copy);
    CHECK(d.clipboard_text().find("TGF-WIN-003") != std::string::npos);
    CHECK(d.clipboard_text().find("parent window 0x0") != std::string::npos);
}

void test_long_text() {
    // A long path without spaces and a script the font does not have.
    const std::string detail = "C:/Users/\xD9\x85/" + std::string(300, 'W');
    Dialog d(report(tgf::diag::Code::LogFileUnavailable, detail.c_str()), 100);
    Dialog plain(report(tgf::diag::Code::LogFileUnavailable, ""), 100);
    CHECK(d.height() > plain.height() + 60);
    const auto& pixels = d.paint();
    // Nothing is drawn in the right margin.
    for (int y = 40; y < d.close_button().y - 20; ++y)
        for (int x = d.width() - 20; x < d.width() - 2; ++x)
            CHECK(pixels[static_cast<std::size_t>(y) * d.width() + x] == 0xFF323232);
}

} // namespace

int main(int argc, char** argv) {
    const char* out = argc > 2 && std::strcmp(argv[1], "--save") == 0 ? argv[2] : nullptr;
    test_input();
    test_long_text();

    // The same numbers must come out on Windows, macOS and Linux.
    struct Case {
        const char* name;
        tgf::diag::Code code;
        int scale;
        unsigned long long expected;
    };
    const Case cases[] = {
        {"error-100", tgf::diag::Code::HostWindowMissing, 100, 0x8c84697e3e0b4b20ull},
        {"warning-100", tgf::diag::Code::SoftwareGpu, 100, 0xc300ba83fd3d7436ull},
        {"warning-150", tgf::diag::Code::SoftwareGpu, 150, 0x5dcd78491c6b5748ull},
        {"error-200", tgf::diag::Code::HostWindowMissing, 200, 0x02823b492f487c4cull},
    };
    bool same = true;
    for (const Case& c : cases) {
        Dialog d(report(c.code, "example detail"), c.scale);
        const auto& pixels = d.paint();
        const unsigned long long h = hash(pixels);
        std::printf("%-12s %4d x %-4d pixels %016llx\n", c.name, d.width(), d.height(), h);
        if (out) save(d, pixels, std::string(out) + "/" + c.name + ".ppm");
        same = same && h == c.expected;
    }
    CHECK(same);
    std::puts("all passed");
    return 0;
}
