// macOS platform tests: hidden windows driven by synthetic Cocoa events.
#import <Cocoa/Cocoa.h>

#include <sys/resource.h>

#include <chrono>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include "test.h"
#include "tgf/diagnostics.h"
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

NSView* view_of(const tgf::Window& w) { return (__bridge NSView*)w.native_handle(); }

NSEvent* key_event(NSEventType type, unsigned short code, NSString* chars, BOOL repeat) {
    return [NSEvent keyEventWithType:type
                            location:NSZeroPoint
                       modifierFlags:0
                           timestamp:0
                        windowNumber:0
                             context:nil
                          characters:chars
         charactersIgnoringModifiers:chars
                           isARepeat:repeat
                             keyCode:code];
}

// (x, y) are client pixels from the top left.
NSEvent* mouse_event(NSView* view, NSEventType type, int x, int y) {
    const CGFloat s = view.window.backingScaleFactor;
    const NSPoint p = [view convertPoint:NSMakePoint(x / s, y / s) toView:nil];
    return [NSEvent mouseEventWithType:type
                              location:p
                         modifierFlags:0
                             timestamp:0
                          windowNumber:view.window.windowNumber
                               context:nil
                           eventNumber:0
                            clickCount:1
                              pressure:1];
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
    NSView* view = view_of(window);
    CHECK(view != nil);

    [view keyDown:key_event(NSEventTypeKeyDown, 0, @"a", NO)];
    const tgf::Event* key = log.last(tgf::EventType::KeyDown);
    CHECK(key && key->key == 'A' && key->scancode == 0 && !key->repeat);
    [view keyDown:key_event(NSEventTypeKeyDown, 124, @"", YES)];
    key = log.last(tgf::EventType::KeyDown);
    CHECK(key && key->key == tgf::key::Right && key->repeat);

    log.text.clear();
    id<NSTextInputClient> input = (id<NSTextInputClient>)view;
    [input insertText:@"h\u00e9\U0001F600\b" replacementRange:NSMakeRange(NSNotFound, 0)];
    CHECK(log.text == "h\xC3\xA9\xF0\x9F\x98\x80"); // control characters ignored
    [input setMarkedText:@"ka"
           selectedRange:NSMakeRange(2, 0)
        replacementRange:NSMakeRange(NSNotFound, 0)];
    const tgf::Event* ime = log.last(tgf::EventType::ImeComposition);
    CHECK(ime && ime->ime_cursor == 2);
    [input unmarkText];
    CHECK(log.count(tgf::EventType::ImeEnd) == 1);

    [view mouseDown:mouse_event(view, NSEventTypeLeftMouseDown, 10, 20)];
    const tgf::Event* down = log.last(tgf::EventType::MouseDown);
    CHECK(down && down->button == tgf::MouseButton::Left && down->x == 10 && down->y == 20);
    [view mouseUp:mouse_event(view, NSEventTypeLeftMouseUp, 10, 20)];
    CHECK(log.count(tgf::EventType::MouseUp) == 1);

    const float s = window.scale();
    [view.window setContentSize:NSMakeSize(500 / s, 400 / s)];
    const tgf::Event* size = log.last(tgf::EventType::Resized);
    CHECK(size && size->width == 500 && size->height == 400);
    CHECK(window.render() && s > 0);

    window.invalidate();
    tgf::platform::wait(20);
}

void test_close_and_destroy() {
    Log log;
    tgf::Window window;
    CHECK(window.create(hidden(log)));
    NSWindow* native = view_of(window).window;
    log.veto_close = true;
    [native.delegate windowShouldClose:native];
    CHECK(window.is_open() && log.count(tgf::EventType::CloseRequested) == 1);
    log.veto_close = false;
    [native.delegate windowShouldClose:native];
    CHECK(!window.is_open());

    CHECK(window.create(hidden(log)));
    log.destroy_on_key = true; // destroying from inside the handler must be safe
    [view_of(window) keyDown:key_event(NSEventTypeKeyDown, 12, @"q", NO)];
    CHECK(!window.is_open() && window.native_handle() == nullptr);
}

void test_window_kinds() {
    Log main_log, log;
    tgf::Window main;
    CHECK(main.create(hidden(main_log)));
    NSView* main_view = view_of(main);

    auto desc = hidden(log);
    desc.owner = &main;
    desc.modal = true;
    tgf::Window dialog;
    CHECK(dialog.create(desc));
    [main_view mouseDown:mouse_event(main_view, NSEventTypeLeftMouseDown, 5, 5)];
    CHECK(main_log.count(tgf::EventType::MouseDown) == 0); // blocked
    dialog.destroy();
    [main_view mouseDown:mouse_event(main_view, NSEventTypeLeftMouseDown, 5, 5)];
    CHECK(main_log.count(tgf::EventType::MouseDown) == 1);

    auto popup_desc = hidden(log);
    popup_desc.kind = tgf::WindowKind::Popup;
    popup_desc.owner = &main;
    tgf::Window popup;
    CHECK(popup.create(popup_desc));
    CHECK([view_of(popup).window isKindOfClass:[NSPanel class]]);
    CHECK(!view_of(popup).window.canBecomeKeyWindow);

    auto child_desc = hidden(log);
    child_desc.kind = tgf::WindowKind::Child;
    tgf::Window child;
    CHECK(!child.create(child_desc)); // a child needs a parent
    child_desc.parent = main.native_handle();
    CHECK(child.create(child_desc));
    CHECK(view_of(child).superview == main_view);

    auto borderless_desc = hidden(log);
    borderless_desc.kind = tgf::WindowKind::Borderless;
    tgf::Window borderless;
    CHECK(borderless.create(borderless_desc));
    CHECK(view_of(borderless).window.titlebarAppearsTransparent);

    // Destroying a parent closes its children without leaving dangling windows.
    main.destroy();
    CHECK(!child.is_open() && !popup.is_open() && borderless.is_open());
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
    tgf::Window window;
    CHECK(window.create(desc));
    CHECK(adjusted == 1);
    std::printf("gpu backend in use: %s\n", window.backend_name());
    CHECK(window.render());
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
    for (int i = 0; i < 5; ++i) tgf::platform::wait(50); // let start-up work finish
    const double cpu = process_cpu_ms();
    const auto idle_start = Clock::now();
    while (Clock::now() - idle_start < std::chrono::seconds(1)) tgf::platform::wait(100);
    const double used = process_cpu_ms() - cpu;
    std::printf("idle CPU time over 1 s: %.1f ms\n", used);
    CHECK(used < 250);
}

void test_clipboard() {
    CHECK(tgf::platform::set_clipboard_text("TGF \xD9\x85 \xF0\x9F\x98\x80"));
    CHECK(tgf::platform::clipboard_text() == "TGF \xD9\x85 \xF0\x9F\x98\x80");
    const unsigned char bytes[4] = {1, 0, 2, 3};
    CHECK(tgf::platform::set_clipboard_data("tgf/test", bytes, 4));
    unsigned char out[64] = {};
    const std::size_t size = tgf::platform::get_clipboard_data("tgf/test", out, sizeof(out));
    CHECK(size == 4 && std::memcmp(out, bytes, 4) == 0);
}

} // namespace

int main() {
    tgf::diag::set_dialogs_enabled(false);
    @autoreleasepool {
        CHECK(tgf::platform::init());
        test_input();
        test_close_and_destroy();
        test_window_kinds();
        test_gpu_and_repair();
        test_loop();
        test_clipboard();
        tgf::platform::shutdown();
        CHECK(!tgf::platform::post([](void*) {}, nullptr));
    }
    TEST_MAIN_END;
}
