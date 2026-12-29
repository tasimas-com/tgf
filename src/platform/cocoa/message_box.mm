// TGF's own error dialog for macOS. It uses plain AppKit on purpose: it must
// keep working when TGF's renderer is what failed.
#include <mutex>
#include <string>
#include <vector>

#include "core/present.h"
#include "platform/cocoa/cocoa_common.h"

@interface TgfReportActions : NSObject <NSWindowDelegate> {
@public
    NSString* _details;
}
@end

@implementation TgfReportActions
- (void)copyDetails:(id)sender {
    [NSPasteboard.generalPasteboard clearContents];
    [NSPasteboard.generalPasteboard setString:_details forType:NSPasteboardTypeString];
}
- (void)closeDialog:(id)sender { [NSApp stopModal]; }
- (void)windowWillClose:(NSNotification*)note { [NSApp stopModal]; }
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

NSTextField* label(NSString* text, BOOL bold, NSColor* color) {
    NSTextField* field = [NSTextField wrappingLabelWithString:text];
    field.font = bold ? [NSFont boldSystemFontOfSize:13] : [NSFont systemFontOfSize:13];
    field.textColor = color;
    field.preferredMaxLayoutWidth = 480;
    [field.widthAnchor constraintEqualToConstant:480].active = YES;
    return field;
}

void show(const Saved& s) noexcept {
    if (g_showing) return; // a problem inside the dialog is already in the log
    g_showing = true;
    @autoreleasepool {
        @try {
            const diag::Entry& entry = diag::describe(s.id);
            const diag::Report report{s.id, &entry, s.detail.c_str(), s.file.c_str(), s.line};
            char full[1000];
            diag::format(report, full, sizeof(full));
            const bool error = entry.severity == diag::Severity::Error;

            [NSApplication sharedApplication];
            TgfReportActions* actions = [TgfReportActions new];
            actions->_details = cocoa::to_ns(full);
            NSButton* copy = [NSButton buttonWithTitle:@"Copy details"
                                                target:actions
                                                action:@selector(copyDetails:)];
            NSButton* close = [NSButton buttonWithTitle:@"Close"
                                                 target:actions
                                                 action:@selector(closeDialog:)];
            close.keyEquivalent = @"\r";
            NSStackView* buttons = [NSStackView stackViewWithViews:@[ copy, close ]];

            NSString* code = [NSString
                stringWithFormat:@"Code: %s (%@:%d)%@", entry.code,
                                 cocoa::to_ns(s.file.c_str()).lastPathComponent, s.line,
                                 s.detail.empty()
                                     ? @""
                                     : [NSString stringWithFormat:@"\nDetails: %@",
                                                                  cocoa::to_ns(s.detail.c_str())]];
            NSStackView* stack = [NSStackView stackViewWithViews:@[
                label(cocoa::to_ns(entry.title), YES,
                      error ? NSColor.systemRedColor : NSColor.systemOrangeColor),
                label(@"What happened", YES, NSColor.secondaryLabelColor),
                label(cocoa::to_ns(entry.cause), NO, NSColor.labelColor),
                label(@"What you can do", YES, NSColor.secondaryLabelColor),
                label(cocoa::to_ns(entry.solution), NO, NSColor.labelColor),
                label(code, NO, NSColor.secondaryLabelColor), buttons
            ]];
            stack.orientation = NSUserInterfaceLayoutOrientationVertical;
            stack.alignment = NSLayoutAttributeLeading;
            stack.spacing = 8;
            stack.edgeInsets = NSEdgeInsetsMake(24, 24, 24, 24);

            NSPanel* panel = [[NSPanel alloc]
                initWithContentRect:NSMakeRect(0, 0, 528, 300)
                          styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable
                            backing:NSBackingStoreBuffered
                              defer:NO];
            panel.releasedWhenClosed = NO;
            panel.title = error ? @"Something went wrong" : @"Warning";
            panel.contentView = stack;
            [panel setContentSize:stack.fittingSize];
            panel.delegate = actions;
            [panel center];
            [NSApp activateIgnoringOtherApps:YES];
            [NSApp runModalForWindow:panel];
            panel.delegate = nil;
            [panel orderOut:nil];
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
