// The window around TGF's message box (src/dialog). Plain AppKit copies the
// pixels, so it keeps working when TGF's renderer is what failed.
#include <mutex>
#include <string>
#include <vector>

#include "core/present.h"
#include "dialog/dialog.h"
#include "platform/cocoa/cocoa_common.h"

@interface TgfReportPanel : NSPanel
@end
@implementation TgfReportPanel
- (BOOL)canBecomeKeyWindow { return YES; } // borderless windows refuse by default
@end

@interface TgfReportView : NSView {
@public
    tgf::dialog::Dialog* _dialog;
    CGFloat _factor; // pixels per point
}
@end

@implementation TgfReportView
- (BOOL)isFlipped { return YES; }
- (BOOL)acceptsFirstResponder { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent*)event { return YES; }
- (void)updateTrackingAreas {
    for (NSTrackingArea* area in self.trackingAreas) [self removeTrackingArea:area];
    [self addTrackingArea:[[NSTrackingArea alloc]
                              initWithRect:self.bounds
                                   options:NSTrackingMouseMoved | NSTrackingMouseEnteredAndExited |
                                           NSTrackingActiveAlways
                                     owner:self
                                  userInfo:nil]];
    [super updateTrackingAreas];
}
- (void)drawRect:(NSRect)dirty {
    const auto& pixels = _dialog->paint();
    const size_t width = static_cast<size_t>(_dialog->width());
    const size_t height = static_cast<size_t>(_dialog->height());
    CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef context = CGBitmapContextCreate(
        const_cast<std::uint32_t*>(pixels.data()), width, height, 8, width * 4, space,
        static_cast<uint32_t>(kCGBitmapByteOrder32Little) |
            static_cast<uint32_t>(kCGImageAlphaNoneSkipFirst));
    CGImageRef image = context ? CGBitmapContextCreateImage(context) : nullptr;
    if (image) {
        NSImage* picture = [[NSImage alloc] initWithCGImage:image size:self.bounds.size];
        [picture drawInRect:self.bounds
                  fromRect:NSZeroRect
                 operation:NSCompositingOperationCopy
                  fraction:1
            respectFlipped:YES
                     hints:nil];
        CGImageRelease(image);
    }
    if (context) CGContextRelease(context);
    CGColorSpaceRelease(space);
}
- (void)act:(tgf::dialog::Action)action {
    if (action == tgf::dialog::Action::Copy) {
        [NSPasteboard.generalPasteboard clearContents];
        if ([NSPasteboard.generalPasteboard
                setString:tgf::cocoa::to_ns(_dialog->clipboard_text().c_str())
                  forType:NSPasteboardTypeString])
            _dialog->mark_copied();
    }
    if (action == tgf::dialog::Action::Close) [NSApp stopModal];
    if (action != tgf::dialog::Action::None) self.needsDisplay = YES;
}
- (NSPoint)pixelAt:(NSEvent*)event {
    const NSPoint p = [self convertPoint:event.locationInWindow fromView:nil];
    return NSMakePoint(p.x * _factor, p.y * _factor);
}
- (void)mouseMoved:(NSEvent*)event {
    const NSPoint p = [self pixelAt:event];
    [self act:_dialog->mouse_move(static_cast<int>(p.x), static_cast<int>(p.y))];
}
- (void)mouseDragged:(NSEvent*)event { [self mouseMoved:event]; }
- (void)mouseExited:(NSEvent*)event { [self act:_dialog->mouse_move(-1, -1)]; }
- (void)mouseDown:(NSEvent*)event {
    const NSPoint p = [self pixelAt:event];
    const auto action = _dialog->mouse_down(static_cast<int>(p.x), static_cast<int>(p.y));
    if (action == tgf::dialog::Action::Drag)
        [self.window performWindowDragWithEvent:event];
    else
        [self act:action];
}
- (void)mouseUp:(NSEvent*)event {
    const NSPoint p = [self pixelAt:event];
    [self act:_dialog->mouse_up(static_cast<int>(p.x), static_cast<int>(p.y))];
}
- (void)keyDown:(NSEvent*)event {
    using tgf::dialog::Key;
    switch (event.keyCode) {
    case 53: [self act:_dialog->key(Key::Escape)]; break;
    case 36:
    case 76: [self act:_dialog->key(Key::Enter)]; break;
    case 49: [self act:_dialog->key(Key::Space)]; break;
    case 48: [self act:_dialog->key(Key::Tab)]; break;
    default: break;
    }
}
@end

namespace tgf {
namespace {

struct Saved { // a copy of a report, safe to keep after report() returns
    diag::Code id;
    std::string detail, file;
    int line;
};

std::mutex g_pending_mutex;
std::vector<Saved> g_pending;
bool g_showing = false; // main thread only

void show(const Saved& s) noexcept {
    if (g_showing) return; // a problem inside the dialog is already in the log
    g_showing = true;
    @autoreleasepool {
        @try {
            const diag::Report report{s.id, &diag::describe(s.id), s.detail.c_str(),
                                      s.file.c_str(), s.line};
            [NSApplication sharedApplication];
            const CGFloat factor = NSScreen.mainScreen ? NSScreen.mainScreen.backingScaleFactor : 1;
            dialog::Dialog box(report, static_cast<int>(factor * 100 + 0.5));
            const NSRect frame =
                NSMakeRect(0, 0, box.width() / factor, box.height() / factor);

            TgfReportPanel* panel =
                [[TgfReportPanel alloc] initWithContentRect:frame
                                                  styleMask:NSWindowStyleMaskBorderless
                                                    backing:NSBackingStoreBuffered
                                                      defer:NO];
            panel.releasedWhenClosed = NO;
            panel.title = cocoa::to_ns(box.window_title());
            panel.hasShadow = YES;
            TgfReportView* view = [[TgfReportView alloc] initWithFrame:frame];
            view->_dialog = &box;
            view->_factor = factor;
            panel.contentView = view;
            [panel makeFirstResponder:view];
            [panel center];
            [NSApp activateIgnoringOtherApps:YES];
            [NSApp runModalForWindow:panel];
            [panel orderOut:nil];
            panel.contentView = nil;
        } @catch (NSException* exception) {
            // The report is already on the console and in the log.
        }
    }
    g_showing = false;
}

} // namespace

namespace cocoa {
void show_pending_reports() noexcept {
    if (!NSThread.isMainThread) return;
    std::vector<Saved> pending;
    {
        const std::lock_guard lock(g_pending_mutex);
        pending.swap(g_pending);
    }
    for (const Saved& s : pending) show(s);
}
} // namespace cocoa

namespace detail {
void present_dialog(const diag::Report& r) noexcept {
    const Saved saved{r.id, r.detail, r.file, r.line};
    // Errors show at once on the main thread; everything else waits for the loop.
    if (r.entry->severity == diag::Severity::Error && NSThread.isMainThread) {
        show(saved);
    } else {
        const std::lock_guard lock(g_pending_mutex);
        g_pending.push_back(saved);
    }
}
} // namespace detail
} // namespace tgf
