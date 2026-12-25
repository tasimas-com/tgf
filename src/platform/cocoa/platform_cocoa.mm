#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

#include <atomic>
#include <cstring>
#include <mutex>
#include <vector>

#include "platform/cocoa/cocoa_common.h"
#include "tgf/platform.h"

namespace tgf::platform {
namespace {

struct PendingTask {
    Task task;
    void* user;
};

std::mutex g_mutex;
std::vector<PendingTask> g_tasks;
bool g_initialized = false; // guarded by g_mutex
std::atomic<bool> g_quit{false};

void run_tasks() noexcept {
    std::vector<PendingTask> tasks;
    {
        const std::lock_guard lock(g_mutex);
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

// Makes a sleeping wait() return. Safe from any thread.
void wake() noexcept {
    @autoreleasepool {
        NSEvent* event = [NSEvent otherEventWithType:NSEventTypeApplicationDefined
                                            location:NSZeroPoint
                                       modifierFlags:0
                                           timestamp:0
                                        windowNumber:0
                                             context:nil
                                             subtype:0
                                               data1:0
                                               data2:0];
        [NSApp postEvent:event atStart:NO];
    }
}

void drain_events(NSDate* first_deadline) noexcept {
    NSDate* deadline = first_deadline;
    while (true) {
        @autoreleasepool {
            NSEvent* event = [NSApp nextEventMatchingMask:NSEventMaskAny
                                                untilDate:deadline
                                                   inMode:NSDefaultRunLoopMode
                                                  dequeue:YES];
            if (!event) return;
            [NSApp sendEvent:event];
        }
        deadline = NSDate.distantPast; // only the first event is waited for
    }
}

// Custom clipboard formats become identifiers the pasteboard accepts.
NSString* pasteboard_type(const char* format) noexcept {
    if (!format || !*format) return nil;
    NSMutableString* type = [NSMutableString stringWithString:@"com.tasimas.tgf."];
    for (const char* p = format; *p; ++p) {
        const char c = *p;
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                        (c >= '0' && c <= '9') || c == '.' || c == '-';
        [type appendFormat:@"%c", ok ? c : '-'];
    }
    return type;
}

bool write_pasteboard(NSString* type, NSData* data, NSString* text) noexcept {
    for (int attempt = 0; attempt < 3; ++attempt) {
        NSPasteboard* board = NSPasteboard.generalPasteboard;
        [board clearContents];
        if (text ? [board setString:text forType:type] : [board setData:data forType:type])
            return true;
        [NSThread sleepForTimeInterval:0.02];
    }
    TGF_REPORT(ClipboardUnavailable, "the pasteboard rejected the data");
    return false;
}

std::size_t copy_out(const void* bytes, std::size_t size, void* out,
                     std::size_t capacity) noexcept {
    if (out && capacity && size) std::memcpy(out, bytes, size < capacity ? size : capacity);
    return size;
}

} // namespace

bool init(bool) noexcept { // macOS handles high DPI itself
    if (!NSThread.isMainThread) {
        TGF_REPORT(PlatformInitFailed, "macOS requires init() on the main thread");
        return false;
    }
    {
        const std::lock_guard lock(g_mutex);
        if (g_initialized) return true;
    }
    @autoreleasepool {
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
        [NSApp finishLaunching];
    }
    g_quit = false;
    const std::lock_guard lock(g_mutex);
    g_initialized = true;
    return true;
}

void shutdown() noexcept {
    const std::lock_guard lock(g_mutex);
    g_initialized = false;
    g_tasks.clear();
}

bool poll() noexcept {
    drain_events(NSDate.distantPast);
    run_tasks();
    cocoa::show_pending_reports();
    return !g_quit;
}

bool wait(int timeout_ms) noexcept {
    cocoa::show_pending_reports();
    if (!g_quit) {
        @autoreleasepool {
            drain_events(timeout_ms < 0
                             ? NSDate.distantFuture
                             : [NSDate dateWithTimeIntervalSinceNow:timeout_ms / 1000.0]);
        }
    }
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
            if (need_wake) {
                // Also reaches hosts that run their own event loop.
                dispatch_async(dispatch_get_main_queue(), ^{
                    run_tasks();
                });
                wake();
            }
        }
    }
    if (!sent) TGF_REPORT(PostWithoutInit, "no running event loop");
    return sent;
}

void cursor_position(int& x, int& y) noexcept {
    const NSPoint p = NSEvent.mouseLocation;
    const CGFloat scale = cocoa::default_scale();
    x = static_cast<int>(p.x * scale);
    y = static_cast<int>((cocoa::primary_height() - p.y) * scale);
}

bool set_clipboard_text(const char* utf8) noexcept {
    if (!utf8) return false;
    @autoreleasepool {
        NSString* text = [NSString stringWithUTF8String:utf8];
        return text && write_pasteboard(NSPasteboardTypeString, nil, text);
    }
}

std::size_t get_clipboard_text(char* out, std::size_t capacity) noexcept {
    @autoreleasepool {
        NSString* text = [NSPasteboard.generalPasteboard stringForType:NSPasteboardTypeString];
        const char* utf8 = text.UTF8String;
        return utf8 ? copy_out(utf8, std::strlen(utf8) + 1, out, capacity) : 0;
    }
}

bool set_clipboard_data(const char* format, const void* data, std::size_t size) noexcept {
    if (!data || !size) return false;
    @autoreleasepool {
        NSString* type = pasteboard_type(format);
        return type && write_pasteboard(type, [NSData dataWithBytes:data length:size], nil);
    }
}

std::size_t get_clipboard_data(const char* format, void* out, std::size_t capacity) noexcept {
    @autoreleasepool {
        NSString* type = pasteboard_type(format);
        if (!type) return 0;
        NSData* data = [NSPasteboard.generalPasteboard dataForType:type];
        return data ? copy_out(data.bytes, data.length, out, capacity) : 0;
    }
}

bool file_dialog(const FileDialog& desc, PathCallback callback, void* user) noexcept {
    if (!NSThread.isMainThread) {
        TGF_REPORT(FileDialogFailed, "file dialogs must be opened on the main thread");
        return false;
    }
    @autoreleasepool {
        @try {
            [NSApplication sharedApplication];
            NSSavePanel* panel = nil;
            if (desc.save) {
                panel = [NSSavePanel savePanel];
            } else {
                NSOpenPanel* open = [NSOpenPanel openPanel];
                open.canChooseFiles = YES;
                open.allowsMultipleSelection = desc.multiple;
                panel = open;
            }
            if (desc.title) panel.message = cocoa::to_ns(desc.title);
            if (desc.filter_pattern) { // "*.png;*.jpg"
                NSMutableArray<UTType*>* types = [NSMutableArray array];
                for (NSString* part in
                     [cocoa::to_ns(desc.filter_pattern) componentsSeparatedByString:@";"]) {
                    NSString* extension = part.pathExtension;
                    if (!extension.length || [extension isEqualToString:@"*"]) continue;
                    if (UTType* type = [UTType typeWithFilenameExtension:extension])
                        [types addObject:type];
                }
                if (types.count) panel.allowedContentTypes = types;
            }
            if ([panel runModal] != NSModalResponseOK) return false; // cancelled
            NSArray<NSURL*>* urls = desc.save ? (panel.URL ? @[ panel.URL ] : @[])
                                              : static_cast<NSOpenPanel*>(panel).URLs;
            for (NSURL* url in urls)
                if (callback && url.path) callback(url.path.UTF8String, user);
            return urls.count > 0;
        } @catch (NSException* exception) {
            TGF_REPORT(FileDialogFailed, "%s",
                       exception.reason ? exception.reason.UTF8String : "unknown");
            return false;
        }
    }
}

} // namespace tgf::platform
