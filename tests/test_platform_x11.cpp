// Linux platform tests: real X server, events sent to the windows, and a second
// connection acting as "another program" for clipboard and drag and drop.
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include "test.h"
#include "tgf/diagnostics.h"
#include "tgf/platform.h"
#include "tgf/window.h"

#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#undef None

namespace {

struct Log {
    std::vector<tgf::Event> events;
    std::vector<std::string> strings;
    std::string text;
    bool veto_close = false;
    bool destroy_on_key = false;

    int count(tgf::EventType type) const {
        int n = 0;
        for (const auto& e : events) n += e.type == type;
        return n;
    }
    const tgf::Event* last(tgf::EventType type) const {
        for (auto it = events.rbegin(); it != events.rend(); ++it)
            if (it->type == type) return &*it;
        return nullptr;
    }
};

bool record(tgf::Window& window, const tgf::Event& event, void* user) {
    auto& log = *static_cast<Log*>(user);
    log.events.push_back(event);
    if (event.text) {
        log.strings.emplace_back(event.text);
        if (event.type == tgf::EventType::Text) log.text += event.text;
    }
    if (event.type == tgf::EventType::KeyDown && log.destroy_on_key) window.destroy();
    return event.type == tgf::EventType::CloseRequested && log.veto_close;
}

tgf::WindowDesc hidden(Log& log) {
    tgf::WindowDesc desc;
    desc.visible = false;
    desc.backend = tgf::Backend::Cpu;
    desc.width = 320;
    desc.height = 200;
    desc.on_event = record;
    desc.user = &log;
    return desc;
}

Display* g_other = nullptr; // "another program"

::Window xid(const tgf::Window& w) {
    return static_cast<::Window>(reinterpret_cast<std::uintptr_t>(w.native_handle()));
}

void settle() {
    XSync(g_other, False);
    for (int i = 0; i < 5; ++i) tgf::platform::wait(10);
}

void send(::Window target, XEvent e, long mask) {
    e.xany.window = target;
    e.xany.display = g_other;
    XSendEvent(g_other, target, False, mask, &e);
    settle();
}

void send_key(::Window w, KeySym sym, bool down = true) {
    XEvent e{};
    e.type = down ? KeyPress : KeyRelease;
    e.xkey.root = DefaultRootWindow(g_other);
    e.xkey.same_screen = True;
    e.xkey.keycode = XKeysymToKeycode(g_other, sym);
    send(w, e, down ? KeyPressMask : KeyReleaseMask);
}

void send_button(::Window w, unsigned button, bool down, int x, int y) {
    XEvent e{};
    e.type = down ? ButtonPress : ButtonRelease;
    e.xbutton.root = DefaultRootWindow(g_other);
    e.xbutton.same_screen = True;
    e.xbutton.button = button;
    e.xbutton.x = x;
    e.xbutton.y = y;
    send(w, e, down ? ButtonPressMask : ButtonReleaseMask);
}

void send_close(::Window w) {
    XEvent e{};
    e.type = ClientMessage;
    e.xclient.message_type = XInternAtom(g_other, "WM_PROTOCOLS", False);
    e.xclient.format = 32;
    e.xclient.data.l[0] = static_cast<long>(XInternAtom(g_other, "WM_DELETE_WINDOW", False));
    send(w, e, 0);
}

double process_cpu_ms() {
    rusage usage{};
    getrusage(RUSAGE_SELF, &usage);
    const auto ms = [](timeval t) { return t.tv_sec * 1000.0 + t.tv_usec / 1000.0; };
    return ms(usage.ru_utime) + ms(usage.ru_stime);
}

void test_input() {
    Log log;
    tgf::Window window;
    CHECK(window.create(hidden(log)));
    const ::Window w = xid(window);
    CHECK(w != 0);

    send_key(w, XK_a);
    const tgf::Event* key = log.last(tgf::EventType::KeyDown);
    CHECK(key && key->key == 'A' && !key->repeat);
    CHECK(log.text == "a");
    send_key(w, XK_a); // still held: a repeat
    key = log.last(tgf::EventType::KeyDown);
    CHECK(key && key->repeat);
    send_key(w, XK_a, false);
    CHECK(log.count(tgf::EventType::KeyUp) == 1);
    send_key(w, XK_Right);
    key = log.last(tgf::EventType::KeyDown);
    CHECK(key && key->key == tgf::key::Right && !key->repeat);
    send_key(w, XK_Return);
    CHECK(log.text == "aa"); // control characters are not text

    send_button(w, 1, true, 10, 20);
    const tgf::Event* down = log.last(tgf::EventType::MouseDown);
    CHECK(down && down->button == tgf::MouseButton::Left && down->x == 10 && down->y == 20);
    send_button(w, 1, false, 10, 20);
    CHECK(log.count(tgf::EventType::MouseUp) == 1);
    send_button(w, 4, true, 0, 0);
    const tgf::Event* wheel = log.last(tgf::EventType::Wheel);
    CHECK(wheel && wheel->wheel_y == 1.0f);

    XResizeWindow(g_other, w, 500, 400);
    settle();
    const tgf::Event* size = log.last(tgf::EventType::Resized);
    CHECK(size && size->width == 500 && size->height == 400);
    CHECK(window.render() && window.scale() > 0);
}

void test_close_and_destroy() {
    Log log;
    tgf::Window window;
    CHECK(window.create(hidden(log)));
    log.veto_close = true;
    send_close(xid(window));
    CHECK(window.is_open() && log.count(tgf::EventType::CloseRequested) == 1);
    log.veto_close = false;
    send_close(xid(window));
    CHECK(!window.is_open());

    CHECK(window.create(hidden(log)));
    log.destroy_on_key = true; // destroying from inside the handler must be safe
    send_key(xid(window), XK_q);
    CHECK(!window.is_open() && window.native_handle() == nullptr);
}

void test_window_kinds() {
    Log main_log, log;
    tgf::Window main;
    CHECK(main.create(hidden(main_log)));

    auto desc = hidden(log);
    desc.owner = &main;
    desc.modal = true;
    tgf::Window dialog;
    CHECK(dialog.create(desc));
    send_button(xid(main), 1, true, 5, 5);
    CHECK(main_log.count(tgf::EventType::MouseDown) == 0); // blocked
    dialog.destroy();
    send_button(xid(main), 1, true, 5, 5);
    CHECK(main_log.count(tgf::EventType::MouseDown) == 1);

    auto popup_desc = hidden(log);
    popup_desc.kind = tgf::WindowKind::Popup;
    popup_desc.owner = &main;
    tgf::Window popup;
    CHECK(popup.create(popup_desc));
    XWindowAttributes attributes;
    CHECK(XGetWindowAttributes(g_other, xid(popup), &attributes) && attributes.override_redirect);

    auto child_desc = hidden(log);
    child_desc.kind = tgf::WindowKind::Child;
    tgf::Window child;
    CHECK(!child.create(child_desc)); // a child needs a parent
    child_desc.parent = main.native_handle();
    CHECK(child.create(child_desc));
    ::Window root = 0, parent = 0, *children = nullptr;
    unsigned count = 0;
    CHECK(XQueryTree(g_other, xid(child), &root, &parent, &children, &count) &&
          parent == xid(main));
    if (children) XFree(children);

    // Destroying a parent closes its children without leaving dangling windows.
    main.destroy();
    CHECK(!child.is_open() && !popup.is_open());

    // A plugin host may destroy its window while the child is open.
    const ::Window host = XCreateSimpleWindow(g_other, DefaultRootWindow(g_other), 0, 0, 100, 100,
                                              0, 0, 0);
    XSync(g_other, False);
    child_desc.parent = reinterpret_cast<void*>(static_cast<std::uintptr_t>(host));
    CHECK(child.create(child_desc));
    XDestroyWindow(g_other, host);
    settle();
    CHECK(!child.is_open());
}

void test_gpu_and_repair() {
    static int adjusted = 0;
    tgf::diag::set_handler(
        [](const tgf::diag::Report& r, void*) {
            adjusted += r.id == tgf::diag::Code::WindowSizeAdjusted;
        },
        nullptr);
    Log log;
    auto desc = hidden(log);
    desc.backend = tgf::kGpuBackend;
    desc.width = -5;
    desc.visible = true;
    tgf::Window window;
    CHECK(window.create(desc));
    CHECK(adjusted == 1);
    std::printf("gpu backend in use: %s\n", window.backend_name());
    settle();
    CHECK(window.render());

    // Pixel check of the CPU renderer on the real screen.
    desc.width = 64;
    desc.height = 64;
    desc.backend = tgf::Backend::Cpu;
    desc.kind = tgf::WindowKind::Popup;
    desc.use_position = true;
    desc.clear_color = {10, 200, 30, 255};
    tgf::Window solid;
    CHECK(solid.create(desc));
    settle();
    CHECK(solid.render());
    XSync(g_other, False);
    tgf::platform::poll();
    if (XImage* image = XGetImage(g_other, xid(solid), 5, 5, 1, 1, AllPlanes, ZPixmap)) {
        CHECK((XGetPixel(image, 0, 0) & 0xFFFFFF) == 0x0AC81E);
        XDestroyImage(image);
    } else {
        CHECK(false);
    }
    tgf::diag::set_handler(nullptr, nullptr);
}

void test_loop() {
    static int ran = 0;
    std::thread worker([] {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        for (int i = 0; i < 100; ++i) CHECK(tgf::platform::post([](void*) { ++ran; }, nullptr));
    });
    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    while (ran < 100 && Clock::now() - start < std::chrono::seconds(5)) tgf::platform::wait(1000);
    worker.join();
    CHECK(ran == 100);

    // Gate: an idle loop must not burn CPU.
    for (int i = 0; i < 5; ++i) tgf::platform::wait(50);
    const double cpu = process_cpu_ms();
    const auto idle_start = Clock::now();
    while (Clock::now() - idle_start < std::chrono::seconds(1)) tgf::platform::wait(100);
    const double used = process_cpu_ms() - cpu;
    std::printf("idle CPU time over 1 s: %.1f ms\n", used);
    CHECK(used < 100);
}

// The other program asks TGF for the clipboard while TGF runs its loop.
std::string fetch(const char* target) {
    const ::Window w = XCreateSimpleWindow(g_other, DefaultRootWindow(g_other), 0, 0, 1, 1, 0, 0, 0);
    XSelectInput(g_other, w, PropertyChangeMask);
    const Atom property = XInternAtom(g_other, "TEST", False);
    XConvertSelection(g_other, XInternAtom(g_other, "CLIPBOARD", False),
                      XInternAtom(g_other, target, False), property, w, CurrentTime);
    XEvent e;
    bool notified = false;
    for (int i = 0; i < 200 && !notified; ++i) {
        XFlush(g_other);
        tgf::platform::wait(5);
        notified = XCheckTypedWindowEvent(g_other, w, SelectionNotify, &e);
    }
    std::string out;
    const auto take = [&](Atom& type) {
        int format = 0;
        unsigned long count = 0, left = 0;
        unsigned char* data = nullptr;
        XGetWindowProperty(g_other, w, property, 0, 1 << 24, True, AnyPropertyType, &type, &format,
                           &count, &left, &data);
        std::size_t added = 0;
        if (data && format == 8) {
            out.append(reinterpret_cast<char*>(data), count);
            added = count;
        }
        if (data) XFree(data);
        return added;
    };
    if (notified && e.xselection.property) {
        Atom type = 0;
        while (XCheckTypedWindowEvent(g_other, w, PropertyNotify, &e)) {
        }
        take(type);
        if (type == XInternAtom(g_other, "INCR", False)) {
            for (int i = 0; i < 1000; ++i) {
                XFlush(g_other);
                tgf::platform::wait(5);
                if (!XCheckTypedWindowEvent(g_other, w, PropertyNotify, &e) ||
                    e.xproperty.state != PropertyNewValue)
                    continue;
                if (!take(type)) break;
            }
        }
    }
    XDestroyWindow(g_other, w);
    return out;
}

void test_clipboard() {
    const char* sample = "TGF \xD9\x85 \xF0\x9F\x98\x80";
    CHECK(tgf::platform::set_clipboard_text(sample));
    CHECK(tgf::platform::clipboard_text() == sample);
    CHECK(fetch("UTF8_STRING") == sample);
    const std::string large(3 * 1024 * 1024, 'x'); // sent in pieces
    CHECK(tgf::platform::set_clipboard_text(large.c_str()));
    CHECK(fetch("UTF8_STRING") == large);
    const unsigned char bytes[4] = {1, 0, 2, 3};
    CHECK(tgf::platform::set_clipboard_data("tgf/test", bytes, 4));
    unsigned char out[64] = {};
    const std::size_t size = tgf::platform::get_clipboard_data("tgf/test", out, sizeof(out));
    CHECK(size == 4 && std::memcmp(out, bytes, 4) == 0);
}

void test_drop() {
    Log log;
    auto desc = hidden(log);
    desc.accept_drops = true;
    tgf::Window window;
    CHECK(window.create(desc));
    const ::Window target = xid(window);
    const ::Window source =
        XCreateSimpleWindow(g_other, DefaultRootWindow(g_other), 0, 0, 1, 1, 0, 0, 0);
    const auto atom = [](const char* n) { return XInternAtom(g_other, n, False); };
    XSetSelectionOwner(g_other, atom("XdndSelection"), source, CurrentTime);
    const auto message = [&](const char* type, long a, long b, long c) {
        XEvent e{};
        e.type = ClientMessage;
        e.xclient.message_type = atom(type);
        e.xclient.format = 32;
        e.xclient.data.l[0] = static_cast<long>(source);
        e.xclient.data.l[1] = a;
        e.xclient.data.l[2] = b;
        e.xclient.data.l[3] = c;
        send(target, e, 0);
    };
    message("XdndEnter", 5L << 24, static_cast<long>(atom("text/uri-list")), 0);
    message("XdndPosition", 0, (7L << 16) | 9, 0);
    message("XdndDrop", 0, CurrentTime, 0);
    XEvent e;
    for (int i = 0; i < 100; ++i) {
        settle();
        if (XCheckTypedEvent(g_other, SelectionRequest, &e)) break;
    }
    CHECK(e.type == SelectionRequest);
    const char list[] = "file:///tmp/a%20file.txt\r\nfile:///tmp/\xD9\x85\r\n";
    XChangeProperty(g_other, e.xselectionrequest.requestor, e.xselectionrequest.property,
                    atom("text/uri-list"), 8, PropModeReplace,
                    reinterpret_cast<const unsigned char*>(list), sizeof(list) - 1);
    XEvent reply{};
    reply.xselection.type = SelectionNotify;
    reply.xselection.requestor = e.xselectionrequest.requestor;
    reply.xselection.selection = e.xselectionrequest.selection;
    reply.xselection.target = e.xselectionrequest.target;
    reply.xselection.property = e.xselectionrequest.property;
    XSendEvent(g_other, target, False, 0, &reply);
    settle();
    CHECK(log.count(tgf::EventType::DropFile) == 2);
    CHECK(log.strings.size() == 2 && log.strings[0] == "/tmp/a file.txt" &&
          log.strings[1] == "/tmp/\xD9\x85");
    XDestroyWindow(g_other, source);
}

// A stand-in zenity checks that the request and the answer are passed through.
void test_file_dialog() {
    if (FILE* f = std::fopen("zenity", "w")) {
        std::fputs("#!/bin/sh\nprintf '%s\\n' \"$@\" > zenity_args\n"
                   "printf '/tmp/one\\n/tmp/two words\\n'\n",
                   f);
        std::fclose(f);
    }
    chmod("zenity", 0755);
    const std::string old = std::getenv("PATH");
    setenv("PATH", (".:" + old).c_str(), 1);
    static std::vector<std::string> paths;
    tgf::platform::FileDialog dialog;
    dialog.multiple = true;
    dialog.filter_name = L"Images";
    dialog.filter_pattern = L"*.png;*.jpg";
    CHECK(tgf::platform::file_dialog(
        dialog, [](const char* p, void*) { paths.emplace_back(p); }, nullptr));
    CHECK(paths.size() == 2 && paths[1] == "/tmp/two words");
    std::string args;
    if (FILE* f = std::fopen("zenity_args", "r")) {
        char buffer[512];
        args.assign(buffer, std::fread(buffer, 1, sizeof(buffer), f));
        std::fclose(f);
    }
    CHECK(args.find("--multiple") != std::string::npos);
    CHECK(args.find("Images | *.png *.jpg") != std::string::npos);
    setenv("PATH", old.c_str(), 1);
    std::remove("zenity");
    std::remove("zenity_args");
}

} // namespace

int main() {
    g_other = XOpenDisplay(nullptr);
    if (!g_other) {
        std::puts("skipped: no X display (run under xvfb-run)");
        return 77;
    }
    tgf::diag::set_dialogs_enabled(false);
    CHECK(tgf::platform::init());
    test_input();
    test_close_and_destroy();
    test_window_kinds();
    test_gpu_and_repair();
    test_loop();
    test_clipboard();
    test_drop();
    test_file_dialog();
    tgf::platform::shutdown();
    CHECK(!tgf::platform::post([](void*) {}, nullptr));
    XCloseDisplay(g_other);
    TEST_MAIN_END;
}
