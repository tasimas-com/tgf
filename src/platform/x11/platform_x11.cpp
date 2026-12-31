#include "platform/x11/x11_common.h"

#include <poll.h>
#include <sys/eventfd.h>
#include <unistd.h>

#include <atomic>
#include <clocale>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <vector>

#include "tgf/core/log.h"
#include "tgf/core/utf8.h"

namespace tgf {
namespace x11 {
namespace {

Connection g_connection;
std::atomic<int> g_wake{-1};

// Xlib's default handler ends the program; a bad request must not do that.
int on_x_error(Display* dpy, XErrorEvent* error) {
    char text[128] = "";
    XGetErrorText(dpy, error->error_code, text, sizeof(text));
    log::write(log::Level::Debug, "X error: %s (request %d)", text, error->request_code);
    return 0;
}

void intern_atoms(Display* dpy, Atoms& a) noexcept {
    const auto atom = [dpy](const char* name) { return XInternAtom(dpy, name, False); };
    a.wm_delete = atom("WM_DELETE_WINDOW");
    a.wm_protocols = atom("WM_PROTOCOLS");
    a.net_ping = atom("_NET_WM_PING");
    a.net_name = atom("_NET_WM_NAME");
    a.net_pid = atom("_NET_WM_PID");
    a.net_state = atom("_NET_WM_STATE");
    a.net_modal = atom("_NET_WM_STATE_MODAL");
    a.net_max_h = atom("_NET_WM_STATE_MAXIMIZED_HORZ");
    a.net_max_v = atom("_NET_WM_STATE_MAXIMIZED_VERT");
    a.net_above = atom("_NET_WM_STATE_ABOVE");
    a.net_type = atom("_NET_WM_WINDOW_TYPE");
    a.net_type_dialog = atom("_NET_WM_WINDOW_TYPE_DIALOG");
    a.net_moveresize = atom("_NET_WM_MOVERESIZE");
    a.motif_hints = atom("_MOTIF_WM_HINTS");
    a.utf8 = atom("UTF8_STRING");
    a.targets = atom("TARGETS");
    a.clipboard = atom("CLIPBOARD");
    a.incr = atom("INCR");
    a.transfer = atom("TGF_TRANSFER");
    a.resource_manager = atom("RESOURCE_MANAGER");
    a.xdnd_aware = atom("XdndAware");
    a.xdnd_enter = atom("XdndEnter");
    a.xdnd_position = atom("XdndPosition");
    a.xdnd_status = atom("XdndStatus");
    a.xdnd_leave = atom("XdndLeave");
    a.xdnd_drop = atom("XdndDrop");
    a.xdnd_finished = atom("XdndFinished");
    a.xdnd_selection = atom("XdndSelection");
    a.xdnd_type_list = atom("XdndTypeList");
    a.xdnd_copy = atom("XdndActionCopy");
    a.uri_list = atom("text/uri-list");
    a.text_utf8 = atom("text/plain;charset=utf-8");
    a.text_plain = atom("text/plain");
}

void open_input_method(Connection& c) noexcept {
    // The input method needs the user's character set.
    const char* current = std::setlocale(LC_CTYPE, nullptr);
    if (current && std::strcmp(current, "C") == 0)
        if (!std::setlocale(LC_CTYPE, "") || !XSupportsLocale()) std::setlocale(LC_CTYPE, "C.UTF-8");
    XSetLocaleModifiers("");
    c.im = XOpenIM(c.dpy, nullptr, nullptr, nullptr);
    if (!c.im) { // the configured input method is not running: use the built-in one
        XSetLocaleModifiers("@im=none");
        c.im = XOpenIM(c.dpy, nullptr, nullptr, nullptr);
    }
    if (!c.im) TGF_REPORT(InputMethodUnavailable, "XOpenIM failed");
}

} // namespace

Connection* connection() noexcept {
    Connection& c = g_connection;
    if (c.dpy) return &c;
    c.dpy = XOpenDisplay(nullptr);
    const char* name = std::getenv("DISPLAY");
    if (!c.dpy && (!name || !*name)) c.dpy = XOpenDisplay(":0"); // repair: the usual display
    if (!c.dpy) return nullptr;
    XSetErrorHandler(on_x_error);
    c.screen = DefaultScreen(c.dpy);
    c.root = RootWindow(c.dpy, c.screen);
    intern_atoms(c.dpy, c.atoms);
    c.helper = XCreateSimpleWindow(c.dpy, c.root, -10, -10, 1, 1, 0, 0, 0);
    XSelectInput(c.dpy, c.helper, PropertyChangeMask);
    XSelectInput(c.dpy, c.root, PropertyChangeMask); // screen scale changes
    int opcode = 0, error = 0, major = XkbMajorVersion, minor = XkbMinorVersion;
    if (XkbQueryExtension(c.dpy, &opcode, &c.xkb_event, &error, &major, &minor)) {
        Bool supported = False;
        XkbSetDetectableAutoRepeat(c.dpy, True, &supported);
        XkbSelectEventDetails(c.dpy, XkbUseCoreKbd, XkbStateNotify, XkbGroupStateMask,
                              XkbGroupStateMask);
    } else {
        c.xkb_event = -1;
    }
    open_input_method(c);
    return &c;
}

void close_connection() noexcept {
    Connection& c = g_connection;
    if (!c.dpy) return;
    if (c.im) XCloseIM(c.im);
    XCloseDisplay(c.dpy);
    c = Connection{};
}

void pump() noexcept {
    Connection& c = g_connection;
    while (c.dpy && XPending(c.dpy)) {
        XEvent event;
        XNextEvent(c.dpy, &event);
        if (XFilterEvent(&event, 0)) continue; // consumed by the input method
        if (event.type == PropertyNotify && event.xproperty.window == c.root) {
            if (event.xproperty.atom == c.atoms.resource_manager) scale_changed();
            continue;
        }
        if (!clipboard_event(event) && !dnd_event(event)) window_event(event);
    }
    flush_redraws();
    if (c.dpy) XFlush(c.dpy);
}

void sleep_until_event(int timeout_ms, int extra_fd) noexcept {
    Connection& c = g_connection;
    flush_redraws();
    if (c.dpy && XPending(c.dpy)) return; // XPending also flushes
    pollfd fds[3];
    nfds_t count = 0;
    if (c.dpy) fds[count++] = {ConnectionNumber(c.dpy), POLLIN, 0};
    if (g_wake >= 0) fds[count++] = {g_wake, POLLIN, 0};
    if (extra_fd >= 0) fds[count++] = {extra_fd, POLLIN, 0};
    if (!count && timeout_ms < 0) return; // nothing could ever wake us
    ::poll(fds, count, timeout_ms);
}

void append_utf8(std::string& out, char32_t code) noexcept {
    char bytes[4];
    out.append(bytes, utf8::encode(code, bytes));
}

std::string to_utf8(const wchar_t* text) noexcept {
    std::string out;
    for (; text && *text; ++text) append_utf8(out, static_cast<char32_t>(*text));
    return out;
}

} // namespace x11

namespace platform {
namespace {

struct PendingTask {
    Task task;
    void* user;
};

std::mutex g_mutex;
std::vector<PendingTask> g_tasks;
bool g_initialized = false; // guarded by g_mutex
std::atomic<bool> g_quit{false};

void wake() noexcept {
    const std::uint64_t one = 1;
    if (x11::g_wake >= 0 && write(x11::g_wake, &one, sizeof(one)) < 0) {
        // Only fails when the counter is full, which already wakes the loop.
    }
}

void run_tasks() noexcept {
    std::vector<PendingTask> tasks;
    {
        const std::lock_guard lock(g_mutex);
        std::uint64_t count = 0;
        if (x11::g_wake >= 0 && read(x11::g_wake, &count, sizeof(count)) < 0) {
            // Nothing was signalled.
        }
        tasks.swap(g_tasks);
    }
    for (const PendingTask& t : tasks) {
        try {
            t.task(t.user);
        } catch (...) {
            TGF_REPORT(CallbackThrew, "a task posted to the UI thread threw");
        }
    }
}

} // namespace

bool init(bool) noexcept { // X11 works in physical pixels
    {
        const std::lock_guard lock(g_mutex);
        if (g_initialized) return true;
    }
    if (!x11::connection()) {
        const char* name = std::getenv("DISPLAY");
        TGF_REPORT(PlatformInitFailed, "cannot open the X11 display '%s' (is DISPLAY set?)",
                   name ? name : "");
        return false;
    }
    x11::g_wake = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    if (x11::g_wake < 0) {
        TGF_REPORT(PlatformInitFailed, "eventfd: %s", std::strerror(errno));
        return false;
    }
    g_quit = false;
    const std::lock_guard lock(g_mutex);
    g_initialized = true;
    return true;
}

void shutdown() noexcept {
    {
        const std::lock_guard lock(g_mutex);
        if (!g_initialized) return;
        g_initialized = false;
        g_tasks.clear();
        close(x11::g_wake);
        x11::g_wake = -1;
    }
    if (!x11::has_windows()) x11::close_connection();
}

bool poll() noexcept {
    x11::pump();
    run_tasks();
    x11::flush_redraws();
    x11::show_pending_reports();
    return !g_quit;
}

bool wait(int timeout_ms) noexcept {
    x11::show_pending_reports();
    if (!g_quit) x11::sleep_until_event(timeout_ms, -1);
    return poll();
}

void quit() noexcept {
    g_quit = true;
    wake();
}

bool post(Task task, void* user) noexcept {
    if (!task) return false;
    bool sent = false;
    {
        const std::lock_guard lock(g_mutex);
        if (g_initialized) {
            const bool need_wake = g_tasks.empty();
            g_tasks.push_back({task, user});
            sent = true;
            if (need_wake) wake();
        }
    }
    if (!sent) TGF_REPORT(PostWithoutInit, "no running event loop"); // outside the lock
    return sent;
}

void cursor_position(int& x, int& y) noexcept {
    x = y = 0;
    x11::Connection* c = x11::connection();
    if (!c) return;
    ::Window root = 0, child = 0;
    int wx = 0, wy = 0;
    unsigned mask = 0;
    XQueryPointer(c->dpy, c->root, &root, &child, &x, &y, &wx, &wy, &mask);
}

} // namespace platform
} // namespace tgf
