// TGF's own error dialog for X11. It uses its own connection and plain X
// drawing on purpose: it must keep working when TGF's renderer is what failed.
#include "platform/x11/x11_common.h"

#include <dlfcn.h>
#include <poll.h>

#include <algorithm>
#include <cstring>
#include <mutex>
#include <vector>

#include "core/present.h"

namespace tgf {
namespace x11 {
namespace {

struct Saved { // a copy of a report, safe to keep after report() returns
    diag::Code id;
    std::string detail, file;
    int line;
};

std::mutex g_pending_mutex;
std::vector<Saved> g_pending;
bool g_showing = false;

// Smooth fonts through libXft when it is installed, else the X server's own.
struct Fonts {
    struct RenderColor {
        unsigned short red, green, blue, alpha;
    };
    struct XftColor {
        unsigned long pixel;
        RenderColor color;
    };
    struct XftFont {
        int ascent, descent, height, max_advance_width;
    };
    struct GlyphInfo {
        unsigned short width, height;
        short x, y, x_off, y_off;
    };

    Display* dpy = nullptr;
    Drawable drawable = 0;
    GC gc = nullptr;
    XFontStruct* core = nullptr;
    void* draw = nullptr;
    XftFont* bold = nullptr;
    XftFont* normal = nullptr;

    XftFont* (*open_name)(Display*, int, const char*) = nullptr;
    void* (*draw_create)(Display*, Drawable, Visual*, Colormap) = nullptr;
    void (*draw_destroy)(void*) = nullptr;
    void (*draw_string)(void*, const XftColor*, XftFont*, int, int, const unsigned char*,
                        int) = nullptr;
    void (*extents)(Display*, XftFont*, const unsigned char*, int, GlyphInfo*) = nullptr;
    void (*close_font)(Display*, XftFont*) = nullptr;

    void open(Display* display, int screen, float scale) noexcept {
        dpy = display;
        static void* library = dlopen("libXft.so.2", RTLD_NOW | RTLD_LOCAL);
        if (library) {
            const auto load = [](auto& f, const char* name) {
                f = reinterpret_cast<std::remove_reference_t<decltype(f)>>(dlsym(library, name));
            };
            load(open_name, "XftFontOpenName");
            load(draw_create, "XftDrawCreate");
            load(draw_destroy, "XftDrawDestroy");
            load(draw_string, "XftDrawStringUtf8");
            load(extents, "XftTextExtentsUtf8");
            load(close_font, "XftFontClose");
        }
        if (open_name && draw_create && draw_destroy && draw_string && extents && close_font) {
            const std::string size = std::to_string(static_cast<int>(14 * scale));
            normal = open_name(dpy, screen, ("sans-serif:pixelsize=" + size).c_str());
            bold = open_name(dpy, screen, ("sans-serif:bold:pixelsize=" + size).c_str());
        }
        if (!normal || !bold) core = XLoadQueryFont(dpy, "fixed");
    }
    bool smooth() const noexcept { return normal && bold; }
    int line_height() const noexcept {
        if (smooth()) return normal->ascent + normal->descent + 2;
        return core ? core->ascent + core->descent + 2 : 16;
    }
    int width(const std::string& text, bool strong) const noexcept {
        if (smooth()) {
            GlyphInfo info{};
            extents(dpy, strong ? bold : normal,
                    reinterpret_cast<const unsigned char*>(text.data()),
                    static_cast<int>(text.size()), &info);
            return info.x_off;
        }
        return core ? XTextWidth(core, text.data(), static_cast<int>(text.size())) : 0;
    }
    void text(const std::string& s, int x, int y, bool strong, unsigned rgb) noexcept {
        if (smooth() && draw) {
            const XftColor color{
                rgb,
                {static_cast<unsigned short>(((rgb >> 16) & 255) * 257),
                 static_cast<unsigned short>(((rgb >> 8) & 255) * 257),
                 static_cast<unsigned short>((rgb & 255) * 257), 0xFFFF}};
            const XftFont* font = strong ? bold : normal;
            draw_string(draw, &color, strong ? bold : normal, x, y + font->ascent,
                        reinterpret_cast<const unsigned char*>(s.data()),
                        static_cast<int>(s.size()));
        } else if (core) {
            XSetForeground(dpy, gc, rgb); // TrueColor screens
            XSetFont(dpy, gc, core->fid);
            XDrawString(dpy, drawable, gc, x, y + core->ascent, s.data(),
                        static_cast<int>(s.size()));
        }
    }
    void close() noexcept {
        if (draw) draw_destroy(draw);
        if (normal) close_font(dpy, normal);
        if (bold) close_font(dpy, bold);
        if (core) XFreeFont(dpy, core);
    }
};

struct Line {
    std::string text;
    bool strong;
    unsigned color;
    int gap; // extra space above
};

void wrap(const Fonts& fonts, std::vector<Line>& lines, const std::string& text, bool strong,
          unsigned color, int gap, int limit) {
    std::string line;
    std::size_t start = 0;
    while (start <= text.size()) {
        std::size_t end = text.find(' ', start);
        if (end == std::string::npos) end = text.size();
        const std::string word = text.substr(start, end - start);
        const std::string longer = line.empty() ? word : line + " " + word;
        if (!line.empty() && fonts.width(longer, strong) > limit) {
            lines.push_back({line, strong, color, gap});
            gap = 0;
            line = word;
        } else {
            line = longer;
        }
        start = end + 1;
    }
    lines.push_back({line, strong, color, gap});
}

void show(const Saved& s) noexcept {
    if (g_showing) return; // a problem inside the dialog is already in the log
    Display* dpy = XOpenDisplay(nullptr);
    if (!dpy) dpy = XOpenDisplay(":0");
    if (!dpy) return; // no screen: the console and log have the report
    g_showing = true;
    block_all(true);

    const diag::Entry& entry = diag::describe(s.id);
    const diag::Report report{s.id, &entry, s.detail.c_str(), s.file.c_str(), s.line};
    char full[1000];
    diag::format(report, full, sizeof(full));
    const bool error = entry.severity == diag::Severity::Error;
    const char* file = std::strrchr(s.file.c_str(), '/');
    file = file ? file + 1 : s.file.c_str();

    const float k = scale();
    const auto px = [k](int v) { return static_cast<int>(v * k); };
    const int screen = DefaultScreen(dpy);
    const int width = px(560), pad = px(24), button_w = px(130), button_h = px(34);
    Fonts fonts;
    fonts.open(dpy, screen, k);

    std::vector<Line> lines;
    const unsigned white = 0xF0F0F0, grey = 0xAAAAAA;
    const int limit = width - 2 * pad;
    wrap(fonts, lines, entry.title, true, error ? 0xFF6B6B : 0xFFBE50, 0, limit);
    wrap(fonts, lines, "What happened", true, grey, px(14), limit);
    wrap(fonts, lines, entry.cause, false, white, px(2), limit);
    wrap(fonts, lines, "What you can do", true, grey, px(12), limit);
    wrap(fonts, lines, entry.solution, false, white, px(2), limit);
    wrap(fonts, lines,
         std::string("Code: ") + entry.code + " (" + file + ":" + std::to_string(s.line) + ")",
         false, grey, px(12), limit);
    if (!s.detail.empty()) wrap(fonts, lines, "Details: " + s.detail, false, grey, 0, limit);

    int content = pad;
    for (const Line& line : lines) content += line.gap + fonts.line_height();
    const int buttons_y = content + px(20);
    const int height = buttons_y + button_h + pad;
    const XRectangle copy{static_cast<short>(width - pad - 2 * button_w - px(10)),
                          static_cast<short>(buttons_y), static_cast<unsigned short>(button_w),
                          static_cast<unsigned short>(button_h)};
    const XRectangle close_button{static_cast<short>(width - pad - button_w), copy.y, copy.width,
                                  copy.height};

    const int x = std::max(0, (DisplayWidth(dpy, screen) - width) / 2);
    const int y = std::max(0, (DisplayHeight(dpy, screen) - height) / 2);
    const ::Window window = XCreateSimpleWindow(dpy, RootWindow(dpy, screen), x, y,
                                                static_cast<unsigned>(width),
                                                static_cast<unsigned>(height), 0, 0, 0x252526);
    const char* title = error ? "Something went wrong" : "Warning";
    XStoreName(dpy, window, title);
    const auto atom = [dpy](const char* name) { return XInternAtom(dpy, name, False); };
    const Atom type = atom("_NET_WM_WINDOW_TYPE_DIALOG"), above = atom("_NET_WM_STATE_ABOVE");
    XChangeProperty(dpy, window, atom("_NET_WM_WINDOW_TYPE"), XA_ATOM, 32, PropModeReplace,
                    reinterpret_cast<const unsigned char*>(&type), 1);
    XChangeProperty(dpy, window, atom("_NET_WM_STATE"), XA_ATOM, 32, PropModeReplace,
                    reinterpret_cast<const unsigned char*>(&above), 1);
    Atom wm_delete = atom("WM_DELETE_WINDOW");
    XSetWMProtocols(dpy, window, &wm_delete, 1);
    XSizeHints hints{};
    hints.flags = PPosition | PMinSize | PMaxSize;
    hints.x = x;
    hints.y = y;
    hints.min_width = hints.max_width = width;
    hints.min_height = hints.max_height = height;
    XSetWMNormalHints(dpy, window, &hints);
    XSelectInput(dpy, window, ExposureMask | ButtonReleaseMask | KeyPressMask);
    fonts.drawable = window;
    fonts.gc = XCreateGC(dpy, window, 0, nullptr);
    if (fonts.smooth())
        fonts.draw = fonts.draw_create(dpy, window, DefaultVisual(dpy, screen),
                                       DefaultColormap(dpy, screen));
    XMapRaised(dpy, window);

    bool copied = false;
    const auto paint = [&] {
        XSetForeground(dpy, fonts.gc, 0x252526);
        XFillRectangle(dpy, window, fonts.gc, 0, 0, static_cast<unsigned>(width),
                       static_cast<unsigned>(height));
        int line_y = pad;
        for (const Line& line : lines) {
            line_y += line.gap;
            fonts.text(line.text, pad, line_y, line.strong, line.color);
            line_y += fonts.line_height();
        }
        const auto draw_button = [&](const XRectangle& r, const std::string& label, unsigned fill) {
            XSetForeground(dpy, fonts.gc, fill);
            XFillRectangle(dpy, window, fonts.gc, r.x, r.y, r.width, r.height);
            fonts.text(label, r.x + (r.width - fonts.width(label, false)) / 2,
                       r.y + (r.height - fonts.line_height()) / 2, false, white);
        };
        draw_button(copy, copied ? "Copied" : "Copy details", 0x3A3A3C);
        draw_button(close_button, "Close", 0x1473E6);
    };
    const auto inside = [](const XRectangle& r, int px_, int py_) {
        return px_ >= r.x && px_ < r.x + r.width && py_ >= r.y && py_ < r.y + r.height;
    };

    for (bool done = false; !done;) {
        while (!done && XPending(dpy)) {
            XEvent e;
            XNextEvent(dpy, &e);
            if (e.type == Expose && e.xexpose.count == 0) {
                paint();
            } else if (e.type == ClientMessage) {
                done = static_cast<Atom>(e.xclient.data.l[0]) == wm_delete;
            } else if (e.type == KeyPress) {
                const KeySym sym = XLookupKeysym(&e.xkey, 0);
                done = sym == XK_Escape || sym == XK_Return;
            } else if (e.type == ButtonRelease && e.xbutton.button == 1) {
                done = inside(close_button, e.xbutton.x, e.xbutton.y);
                if (inside(copy, e.xbutton.x, e.xbutton.y)) {
                    copied = platform::set_clipboard_text(full);
                    paint();
                }
            }
        }
        if (done) break;
        pump(); // the application keeps repainting and can serve the clipboard
        XFlush(dpy);
        pollfd fds[2] = {{ConnectionNumber(dpy), POLLIN, 0}, {-1, POLLIN, 0}};
        if (Connection* c = connection()) fds[1].fd = ConnectionNumber(c->dpy);
        if (!XPending(dpy)) ::poll(fds, 2, 200);
    }

    fonts.close();
    XFreeGC(dpy, fonts.gc);
    XDestroyWindow(dpy, window);
    XCloseDisplay(dpy);
    block_all(false);
    g_showing = false;
}

} // namespace

void show_pending_reports() noexcept {
    std::vector<Saved> pending;
    {
        const std::lock_guard lock(g_pending_mutex);
        pending.swap(g_pending);
    }
    for (const Saved& s : pending) show(s);
}

} // namespace x11

namespace detail {
void present_dialog(const diag::Report& r) noexcept {
    const x11::Saved saved{r.id, r.detail, r.file, r.line};
    // Warnings wait for the event loop, so they never interrupt half-done work.
    if (r.entry->severity == diag::Severity::Error) {
        x11::show(saved);
    } else {
        const std::lock_guard lock(x11::g_pending_mutex);
        x11::g_pending.push_back(saved);
    }
}
} // namespace detail
} // namespace tgf
