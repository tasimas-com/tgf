// Windows platform tests: hidden windows driven by real window messages.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include "test.h"
#include "tgf/platform.h"
#include "tgf/window.h"

namespace {

struct Log {
    std::vector<tgf::Event> events;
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
    if (event.text && event.type == tgf::EventType::Text) log.text += event.text;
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

HWND hwnd_of(const tgf::Window& window) { return static_cast<HWND>(window.native_handle()); }

double process_cpu_ms() {
    FILETIME created, exited, kernel, user;
    GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user);
    const auto ms = [](FILETIME t) {
        return ((static_cast<unsigned long long>(t.dwHighDateTime) << 32) | t.dwLowDateTime) /
               10000.0;
    };
    return ms(kernel) + ms(user);
}

void test_input() {
    Log log;
    tgf::Window window;
    CHECK(window.create(hidden(log)));
    const HWND h = hwnd_of(window);

    SendMessageW(h, WM_KEYDOWN, 'A', (0x1E << 16) | 1);
    const tgf::Event* key = log.last(tgf::EventType::KeyDown);
    CHECK(key && key->key == 'A' && key->scancode == 0x1E && !key->repeat);
    SendMessageW(h, WM_KEYDOWN, VK_RIGHT, (0x14D << 16) | (1 << 30));
    key = log.last(tgf::EventType::KeyDown);
    CHECK(key && key->scancode == 0x14D && key->repeat);

    for (wchar_t c : {L'h', L'\x00E9', L'\xD83D', L'\xDE00', L'\b', L'\xDC00'})
        SendMessageW(h, WM_CHAR, c, 0);
    CHECK(log.text == "h\xC3\xA9\xF0\x9F\x98\x80"); // control and stray units ignored

    SendMessageW(h, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(10, 20));
    const tgf::Event* down = log.last(tgf::EventType::MouseDown);
    CHECK(down && down->button == tgf::MouseButton::Left && down->x == 10 && down->y == 20);
    SendMessageW(h, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(-5, 30));
    const tgf::Event* move = log.last(tgf::EventType::MouseMove);
    CHECK(move && move->x == -5 && move->y == 30);
    SendMessageW(h, WM_LBUTTONUP, 0, MAKELPARAM(10, 20));
    CHECK(log.count(tgf::EventType::MouseUp) == 1);

    SendMessageW(h, WM_MOUSEWHEEL, MAKEWPARAM(0, 30), 0); // a quarter notch
    const tgf::Event* wheel = log.last(tgf::EventType::Wheel);
    CHECK(wheel && wheel->wheel_y > 0.24f && wheel->wheel_y < 0.26f);

    SetWindowPos(h, nullptr, 0, 0, 500, 400, SWP_NOMOVE | SWP_NOZORDER);
    CHECK(log.count(tgf::EventType::Resized) >= 1);
    CHECK(window.render() && window.scale() > 0);
}

void test_close_and_destroy() {
    Log log;
    tgf::Window window;
    CHECK(window.create(hidden(log)));
    log.veto_close = true;
    SendMessageW(hwnd_of(window), WM_CLOSE, 0, 0);
    CHECK(window.is_open() && log.count(tgf::EventType::CloseRequested) == 1);
    log.veto_close = false;
    SendMessageW(hwnd_of(window), WM_CLOSE, 0, 0);
    CHECK(!window.is_open());

    CHECK(window.create(hidden(log)));
    log.destroy_on_key = true; // destroying from inside the handler must be safe
    SendMessageW(hwnd_of(window), WM_KEYDOWN, 'Q', 1);
    CHECK(!window.is_open() && window.native_handle() == nullptr);
}

void test_window_kinds() {
    Log log;
    tgf::Window main;
    CHECK(main.create(hidden(log)));

    auto desc = hidden(log);
    desc.owner = &main;
    desc.modal = true;
    tgf::Window dialog;
    CHECK(dialog.create(desc));
    CHECK(!IsWindowEnabled(hwnd_of(main)));
    dialog.destroy();
    CHECK(IsWindowEnabled(hwnd_of(main)));
    CHECK(dialog.create(desc));
    SendMessageW(hwnd_of(dialog), WM_CLOSE, 0, 0);
    CHECK(IsWindowEnabled(hwnd_of(main)) && !dialog.is_open());

    auto popup_desc = hidden(log);
    popup_desc.kind = tgf::WindowKind::Popup;
    popup_desc.owner = &main;
    tgf::Window popup;
    CHECK(popup.create(popup_desc));
    CHECK(GetWindowLongPtrW(hwnd_of(popup), GWL_EXSTYLE) & WS_EX_NOACTIVATE);

    auto child_desc = hidden(log);
    child_desc.kind = tgf::WindowKind::Child;
    tgf::Window child;
    CHECK(!child.create(child_desc)); // a child needs a parent
    child_desc.parent = main.native_handle();
    CHECK(child.create(child_desc));
    CHECK(GetParent(hwnd_of(child)) == hwnd_of(main));

    auto borderless_desc = hidden(log);
    borderless_desc.kind = tgf::WindowKind::Borderless;
    borderless_desc.hit_test = [](tgf::Window&, int, int y, void*) {
        return y < 32 ? tgf::Hit::Caption : tgf::Hit::Client;
    };
    tgf::Window borderless;
    CHECK(borderless.create(borderless_desc));
    RECT outer{}, inner{};
    GetWindowRect(hwnd_of(borderless), &outer);
    GetClientRect(hwnd_of(borderless), &inner);
    CHECK(inner.right == outer.right - outer.left && inner.bottom == outer.bottom - outer.top);
    const auto hit = [&](int x, int y) {
        return SendMessageW(hwnd_of(borderless), WM_NCHITTEST, 0,
                            MAKELPARAM(outer.left + x, outer.top + y));
    };
    CHECK(hit(100, 20) == HTCAPTION && hit(100, 100) == HTCLIENT && hit(1, 1) == HTTOPLEFT);

    // Destroying a parent closes its children without leaving dangling windows.
    main.destroy();
    CHECK(!child.is_open() && !popup.is_open());
}

void test_loop() {
    int ran = 0;
    std::thread worker([&] {
        Sleep(50);
        for (int i = 0; i < 100; ++i)
            CHECK(tgf::platform::post([](void* u) { ++*static_cast<int*>(u); }, &ran));
    });
    const ULONGLONG start = GetTickCount64();
    while (ran < 100 && GetTickCount64() - start < 5000) tgf::platform::wait(1000);
    worker.join();
    CHECK(ran == 100);

    // Gate: an idle loop must not burn CPU.
    tgf::platform::poll();
    const double cpu = process_cpu_ms();
    const ULONGLONG idle_start = GetTickCount64();
    while (GetTickCount64() - idle_start < 1000)
        tgf::platform::wait(static_cast<int>(1000 - (GetTickCount64() - idle_start)));
    const double used = process_cpu_ms() - cpu;
    std::printf("idle CPU time over 1 s: %.1f ms\n", used);
    CHECK(used < 100);
}

void test_clipboard() {
    // Another program can hold the clipboard for a moment, so retry.
    const auto retry = [](auto&& f) {
        for (int i = 0; i < 20; ++i) {
            if (f()) return true;
            Sleep(25);
        }
        return false;
    };
    CHECK(retry([] { return tgf::platform::set_clipboard_text("TGF \xD9\x85 \xF0\x9F\x98\x80"); }));
    CHECK(tgf::platform::clipboard_text() == "TGF \xD9\x85 \xF0\x9F\x98\x80");
    const unsigned char bytes[4] = {1, 0, 2, 3};
    CHECK(retry([&] { return tgf::platform::set_clipboard_data("tgf/test", bytes, 4); }));
    unsigned char out[64] = {};
    const std::size_t size = tgf::platform::get_clipboard_data("tgf/test", out, sizeof(out));
    CHECK(size >= 4 && std::memcmp(out, bytes, 4) == 0);
}

} // namespace

int main() {
    CHECK(tgf::platform::init());
    test_input();
    test_close_and_destroy();
    test_window_kinds();
    test_loop();
    test_clipboard();
    tgf::platform::shutdown();
    CHECK(!tgf::platform::post([](void*) {}, nullptr));
    TEST_MAIN_END;
}
