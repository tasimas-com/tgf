#pragma once
// Internal helpers shared by the macOS sources (Objective-C++ with ARC).
#import <Cocoa/Cocoa.h>

#include <cwchar>

#include "tgf/diagnostics.h"
#include "tgf/window.h"

namespace tgf::cocoa {

inline NSString* to_ns(const char* utf8) noexcept {
    NSString* text = utf8 ? [NSString stringWithUTF8String:utf8] : nil;
    return text ? text : @"";
}

inline NSString* to_ns(const wchar_t* wide) noexcept { // wchar_t is UTF-32 here
    if (!wide) return @"";
    NSString* text = [[NSString alloc] initWithBytes:wide
                                              length:std::wcslen(wide) * sizeof(wchar_t)
                                            encoding:NSUTF32LittleEndianStringEncoding];
    return text ? text : @"";
}

// TGF screen coordinates are pixels from the top left of the primary screen;
// Cocoa uses points from the bottom left.
inline CGFloat primary_height() noexcept {
    NSScreen* screen = NSScreen.screens.firstObject;
    return screen ? screen.frame.size.height : 0;
}

inline CGFloat default_scale() noexcept {
    NSScreen* screen = NSScreen.mainScreen;
    return screen ? screen.backingScaleFactor : 1.0;
}

// Implemented in message_box.mm.
void show_pending_reports() noexcept;

} // namespace tgf::cocoa
