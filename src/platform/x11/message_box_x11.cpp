// The window around TGF's message box (src/dialog). It uses its own connection
// and plain XPutImage, so it keeps working when TGF's renderer is what failed.
#include "platform/x11/x11_common.h"

#include <poll.h>

#include <algorithm>
#include <mutex>
#include <vector>

#include "core/present.h"
#include "dialog/dialog.h"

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

void show(const Saved& s) noexcept {
    if (g_showing) return; // a problem inside the dialog is already in the log
    Display* dpy = XOpenDisplay(nullptr);
    if (!dpy) dpy = XOpenDisplay(":0");
    if (!dpy) return; // no screen: the console and log have the report
    g_showing = true;
    block_all(true);

    const diag::Report report{s.id, &diag::describe(s.id), s.detail.c_str(), s.file.c_str(),
                              s.line};
    dialog::Dialog d(report, static_cast<int>(scale() * 100 + 0.5f));
    const int screen = DefaultScreen(dpy), width = d.width(), height = d.height();
    const int x = std::max(0, (DisplayWidth(dpy, screen) - width) / 2);
    const int y = std::max(0, (DisplayHeight(dpy, screen) - height) / 2);
    const ::Window window = XCreateSimpleWindow(dpy, RootWindow(dpy, screen), x, y,
                                                static_cast<unsigned>(width),
                                                static_cast<unsigned>(height), 0, 0, 0x323232);
    XStoreName(dpy, window, d.window_title());
    const auto atom = [dpy](const char* name) { return XInternAtom(dpy, name, False); };
    const Atom type = atom("_NET_WM_WINDOW_TYPE_DIALOG"), above = atom("_NET_WM_STATE_ABOVE");
    XChangeProperty(dpy, window, atom("_NET_WM_WINDOW_TYPE"), XA_ATOM, 32, PropModeReplace,
                    reinterpret_cast<const unsigned char*>(&type), 1);
    XChangeProperty(dpy, window, atom("_NET_WM_STATE"), XA_ATOM, 32, PropModeReplace,
                    reinterpret_cast<const unsigned char*>(&above), 1);
    // No system title bar: the box draws its own.
    const long motif[5] = {2, 0, 0, 0, 0};
    const Atom hints_atom = atom("_MOTIF_WM_HINTS");
    XChangeProperty(dpy, window, hints_atom, hints_atom, 32, PropModeReplace,
                    reinterpret_cast<const unsigned char*>(motif), 5);
    Atom wm_delete = atom("WM_DELETE_WINDOW");
    XSetWMProtocols(dpy, window, &wm_delete, 1);
    XSizeHints hints{};
    hints.flags = PPosition | PMinSize | PMaxSize;
    hints.x = x;
    hints.y = y;
    hints.min_width = hints.max_width = width;
    hints.min_height = hints.max_height = height;
    XSetWMNormalHints(dpy, window, &hints);
    XSelectInput(dpy, window, ExposureMask | ButtonPressMask | ButtonReleaseMask | KeyPressMask |
                                  PointerMotionMask | LeaveWindowMask);
    const GC gc = XCreateGC(dpy, window, 0, nullptr);
    XMapRaised(dpy, window);

    const auto paint = [&] {
        const auto& pixels = d.paint();
        XImage* image = XCreateImage(
            dpy, DefaultVisual(dpy, screen), static_cast<unsigned>(DefaultDepth(dpy, screen)),
            ZPixmap, 0, reinterpret_cast<char*>(const_cast<std::uint32_t*>(pixels.data())),
            static_cast<unsigned>(width), static_cast<unsigned>(height), 32, 0);
        if (!image) return;
        image->byte_order = LSBFirst;
        XPutImage(dpy, window, gc, image, 0, 0, 0, 0, static_cast<unsigned>(width),
                  static_cast<unsigned>(height));
        image->data = nullptr; // the pixels belong to the dialog
        XDestroyImage(image);
    };

    bool done = false, dragging = false;
    int grab_x = 0, grab_y = 0;
    const auto act = [&](dialog::Action action) {
        if (action == dialog::Action::Copy) {
            if (platform::set_clipboard_text(d.clipboard_text().c_str())) d.mark_copied();
            paint();
        } else if (action == dialog::Action::Repaint) {
            paint();
        } else if (action == dialog::Action::Close) {
            done = true;
        }
        return action;
    };

    while (!done) {
        while (!done && XPending(dpy)) {
            XEvent e;
            XNextEvent(dpy, &e);
            if (e.type == Expose && e.xexpose.count == 0) {
                paint();
            } else if (e.type == ClientMessage) {
                done = static_cast<Atom>(e.xclient.data.l[0]) == wm_delete;
            } else if (e.type == KeyPress) {
                const KeySym sym = XLookupKeysym(&e.xkey, 0);
                if (sym == XK_Escape) act(d.key(dialog::Key::Escape));
                if (sym == XK_Return || sym == XK_KP_Enter) act(d.key(dialog::Key::Enter));
                if (sym == XK_space) act(d.key(dialog::Key::Space));
                if (sym == XK_Tab) act(d.key(dialog::Key::Tab));
            } else if (e.type == MotionNotify) {
                if (dragging)
                    XMoveWindow(dpy, window, e.xmotion.x_root - grab_x, e.xmotion.y_root - grab_y);
                else
                    act(d.mouse_move(e.xmotion.x, e.xmotion.y));
            } else if (e.type == LeaveNotify) {
                act(d.mouse_move(-1, -1));
            } else if (e.type == ButtonPress && e.xbutton.button == 1) {
                if (act(d.mouse_down(e.xbutton.x, e.xbutton.y)) == dialog::Action::Drag) {
                    dragging = true;
                    grab_x = e.xbutton.x;
                    grab_y = e.xbutton.y;
                }
            } else if (e.type == ButtonRelease && e.xbutton.button == 1) {
                if (dragging)
                    dragging = false;
                else
                    act(d.mouse_up(e.xbutton.x, e.xbutton.y));
            }
        }
        if (done) break;
        pump(); // the application keeps repainting and can serve the clipboard
        XFlush(dpy);
        pollfd fds[2] = {{ConnectionNumber(dpy), POLLIN, 0}, {-1, POLLIN, 0}};
        if (Connection* c = connection()) fds[1].fd = ConnectionNumber(c->dpy);
        if (!XPending(dpy)) ::poll(fds, 2, 200);
    }

    XFreeGC(dpy, gc);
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
