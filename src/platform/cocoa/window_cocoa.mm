#include <algorithm>
#include <new>
#include <string>
#include <vector>

#include "platform/cocoa/cocoa_common.h"
#include "render/renderer.h"
#include "tgf/platform.h"

@class TgfView;

namespace tgf {

struct Window::Impl {
    Window* self = nullptr;
    NSWindow* window = nil; // nil for Child windows
    TgfView* view = nil;    // nil once the native window is closed
    Impl* owner = nullptr;
    detail::Renderer* renderer = nullptr;
    EventHandler handler = nullptr;
    HitTest hit_test = nullptr;
    void* user = nullptr;
    Color clear_color{};
    WindowKind kind = WindowKind::Normal;
    bool modal = false;
    int blocked = 0; // open modal dialogs
    int depth = 0;   // nested handler calls
    bool dead = false;
    bool redraw_queued = false;
    NSPoint ime_position{};

    bool draw() noexcept;
    void enter() noexcept { ++depth; }
    void leave() noexcept {
        if (--depth == 0 && dead) delete this;
    }
};

namespace {

std::vector<Window::Impl*> g_windows; // main thread only

bool emit(Window::Impl& impl, const Event& event) noexcept {
    if (!impl.handler || impl.dead) return false;
    impl.enter();
    bool consumed = false;
    try {
        consumed = impl.handler(*impl.self, event, impl.user);
    } catch (...) { // an exception must never reach AppKit
        TGF_REPORT(CallbackThrew, "while handling %s", event_name(event.type));
    }
    impl.leave();
    return consumed;
}

std::uint8_t modifiers(NSEventModifierFlags flags) noexcept {
    std::uint8_t mods = 0;
    if (flags & NSEventModifierFlagShift) mods |= ModShift;
    if (flags & NSEventModifierFlagControl) mods |= ModCtrl;
    if (flags & NSEventModifierFlagOption) mods |= ModAlt;
    if (flags & NSEventModifierFlagCommand) mods |= ModSuper;
    return mods;
}

Event make_event(EventType type) noexcept {
    Event event;
    event.type = type;
    event.mods = modifiers(NSEvent.modifierFlags);
    return event;
}

// macOS key codes are physical; translate to tgf::key / ASCII.
int key_of(unsigned short code, NSString* characters) noexcept {
    switch (code) {
    case 36: case 76: return key::Enter;
    case 48: return key::Tab;
    case 49: return key::Space;
    case 51: return key::Backspace;
    case 53: return key::Escape;
    case 115: return key::Home;
    case 116: return key::PageUp;
    case 117: return key::Delete;
    case 119: return key::End;
    case 121: return key::PageDown;
    case 123: return key::Left;
    case 124: return key::Right;
    case 125: return key::Down;
    case 126: return key::Up;
    default: break;
    }
    static constexpr unsigned short kFunction[] = {122, 120, 99,  118, 96,  97,
                                                   98,  100, 101, 109, 103, 111};
    for (int i = 0; i < 12; ++i)
        if (kFunction[i] == code) return key::F1 + i;
    static constexpr unsigned short kDigits[] = {29, 18, 19, 20, 21, 23, 22, 26, 28, 25};
    for (int i = 0; i < 10; ++i)
        if (kDigits[i] == code) return '0' + i;
    if (characters.length == 1) { // letters follow the keyboard layout
        const unichar c = [characters characterAtIndex:0];
        if (c >= 'a' && c <= 'z') return c - 'a' + 'A';
        if (c >= 'A' && c <= 'Z') return c;
    }
    // Non-Latin layouts: fall back to the US position.
    static constexpr struct { unsigned short code; char letter; } kLetters[] = {
        {0, 'A'},  {11, 'B'}, {8, 'C'},  {2, 'D'},  {14, 'E'}, {3, 'F'},  {5, 'G'},
        {4, 'H'},  {34, 'I'}, {38, 'J'}, {40, 'K'}, {37, 'L'}, {46, 'M'}, {45, 'N'},
        {31, 'O'}, {35, 'P'}, {12, 'Q'}, {15, 'R'}, {1, 'S'},  {17, 'T'}, {32, 'U'},
        {9, 'V'},  {13, 'W'}, {7, 'X'},  {16, 'Y'}, {6, 'Z'}};
    for (const auto& entry : kLetters)
        if (entry.code == code) return entry.letter;
    return 0;
}

void keep_until_pool_drains(id object) noexcept {
    // The object may be running the method that closed it.
    if (object) CFAutorelease(CFBridgingRetain(object));
}

} // namespace
} // namespace tgf

@interface TgfView : NSView <NSTextInputClient, NSWindowDelegate, NSDraggingDestination> {
@public
    tgf::Window::Impl* _impl;
    NSString* _marked;
}
@end

namespace tgf {
namespace {

void close_native(Window::Impl& impl) noexcept {
    if (!impl.view) return;
    // Children and owned windows go first, as on Windows.
    const std::vector<Window::Impl*> all = g_windows;
    for (Window::Impl* other : all)
        if (other != &impl && other->view &&
            (other->owner == &impl || [other->view isDescendantOf:impl.view]))
            close_native(*other);
    g_windows.erase(std::remove(g_windows.begin(), g_windows.end(), &impl), g_windows.end());

    TgfView* view = impl.view;
    NSWindow* window = impl.window;
    view->_impl = nullptr;
    impl.view = nil;
    impl.window = nil;
    delete impl.renderer;
    impl.renderer = nullptr;
    [NSNotificationCenter.defaultCenter removeObserver:view];
    if (window) {
        window.delegate = nil;
        if (window.parentWindow) [window.parentWindow removeChildWindow:window];
        [window orderOut:nil];
        [window close];
        keep_until_pool_drains(window);
    } else {
        [view removeFromSuperview];
    }
    keep_until_pool_drains(view);

    Window::Impl* owner = impl.owner;
    impl.owner = nullptr;
    if (impl.modal && owner && owner->view) {
        --owner->blocked;
        if (owner->window.visible) [owner->window makeKeyAndOrderFront:nil];
    }
}

} // namespace

bool Window::Impl::draw() noexcept {
    if (!renderer || !view) return false;
    if (renderer->clear_and_present(clear_color)) return true;
    if (renderer->backend() != Backend::Cpu) {
        // Repair: the graphics device failed, keep the window alive on the CPU.
        delete renderer;
        renderer = detail::create_cpu_renderer((__bridge void*)view);
        const NSSize pixels = [view convertSizeToBacking:view.bounds.size];
        if (renderer &&
            renderer->resize(static_cast<int>(pixels.width), static_cast<int>(pixels.height)) &&
            renderer->clear_and_present(clear_color)) {
            TGF_REPORT(GpuLost, "switched to the CPU renderer");
            return true;
        }
    }
    if (view.window.visible)
        TGF_REPORT(FrameNotShown, "renderer %s", renderer ? renderer->name() : "none");
    return false;
}

} // namespace tgf

@implementation TgfView

- (instancetype)initWithFrame:(NSRect)frame {
    if ((self = [super initWithFrame:frame])) {
        [NSNotificationCenter.defaultCenter
            addObserver:self
               selector:@selector(keyboardChanged:)
                   name:NSTextInputContextKeyboardSelectionDidChangeNotification
                 object:nil];
    }
    return self;
}

- (BOOL)isFlipped { return YES; } // y grows downwards, as in TGF
- (BOOL)acceptsFirstResponder { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent*)event { return YES; }
- (BOOL)mouseDownCanMoveWindow { return NO; }

- (BOOL)inputAllowed { return _impl && _impl->blocked == 0; }

- (void)send:(const tgf::Event&)event {
    if (_impl) tgf::emit(*_impl, event);
}

// ---- size, position, focus -------------------------------------------------

- (void)resized {
    if (!_impl || !_impl->renderer) return;
    const NSSize pixels = [self convertSizeToBacking:self.bounds.size];
    const int width = static_cast<int>(pixels.width), height = static_cast<int>(pixels.height);
    if (width <= 0 || height <= 0) return;
    _impl->renderer->resize(width, height);
    if (self.window.visible) _impl->draw();
    tgf::Event event = tgf::make_event(tgf::EventType::Resized);
    event.width = width;
    event.height = height;
    [self send:event];
}

- (void)setFrameSize:(NSSize)size {
    const BOOL changed = !NSEqualSizes(size, self.frame.size);
    [super setFrameSize:size];
    if (changed) [self resized];
}

- (void)viewDidChangeBackingProperties {
    [super viewDidChangeBackingProperties];
    if (!_impl || !_impl->renderer) return;
    [self resized];
    tgf::Event event = tgf::make_event(tgf::EventType::DpiChanged);
    event.scale = static_cast<float>(self.window ? self.window.backingScaleFactor : 1.0);
    [self send:event];
}

- (void)windowDidMove:(NSNotification*)note {
    NSWindow* window = self.window;
    if (!window) return;
    const NSRect content = [window contentRectForFrameRect:window.frame];
    tgf::Event event = tgf::make_event(tgf::EventType::Moved);
    event.x = static_cast<int>(content.origin.x * window.backingScaleFactor);
    event.y = static_cast<int>((tgf::cocoa::primary_height() - NSMaxY(content)) *
                               window.backingScaleFactor);
    [self send:event];
}

- (void)windowDidBecomeKey:(NSNotification*)note {
    [self send:tgf::make_event(tgf::EventType::FocusGained)];
}
- (void)windowDidResignKey:(NSNotification*)note {
    [self send:tgf::make_event(tgf::EventType::FocusLost)];
}

- (BOOL)windowShouldClose:(NSWindow*)sender {
    if (!_impl || _impl->blocked) return NO;
    tgf::Window::Impl* impl = _impl;
    impl->enter();
    if (!tgf::emit(*impl, tgf::make_event(tgf::EventType::CloseRequested)) && !impl->dead)
        tgf::close_native(*impl);
    impl->leave();
    return NO; // TGF closes the window itself
}

- (void)keyboardChanged:(NSNotification*)note {
    if (self.window.keyWindow) [self send:tgf::make_event(tgf::EventType::InputLanguageChanged)];
}

// ---- keyboard and text -----------------------------------------------------

- (void)keyDown:(NSEvent*)native {
    if (![self inputAllowed]) return;
    tgf::Event event = tgf::make_event(tgf::EventType::KeyDown);
    event.mods = tgf::modifiers(native.modifierFlags);
    event.key = tgf::key_of(native.keyCode, native.charactersIgnoringModifiers);
    event.scancode = native.keyCode;
    event.repeat = native.ARepeat;
    tgf::Window::Impl* impl = _impl;
    impl->enter();
    const bool consumed = tgf::emit(*impl, event);
    impl->leave();
    if (!consumed && _impl) [self interpretKeyEvents:@[ native ]]; // produces text and IME
}

- (void)keyUp:(NSEvent*)native {
    if (![self inputAllowed]) return;
    tgf::Event event = tgf::make_event(tgf::EventType::KeyUp);
    event.mods = tgf::modifiers(native.modifierFlags);
    event.key = tgf::key_of(native.keyCode, native.charactersIgnoringModifiers);
    event.scancode = native.keyCode;
    [self send:event];
}

- (void)flagsChanged:(NSEvent*)native {
    if (![self inputAllowed]) return;
    int key = 0;
    NSEventModifierFlags flag = 0;
    switch (native.keyCode) {
    case 56: case 60: key = 0x10; flag = NSEventModifierFlagShift; break;
    case 59: case 62: key = 0x11; flag = NSEventModifierFlagControl; break;
    case 58: case 61: key = 0x12; flag = NSEventModifierFlagOption; break;
    case 54: case 55: key = 0x5B; flag = NSEventModifierFlagCommand; break;
    default: return;
    }
    tgf::Event event = tgf::make_event((native.modifierFlags & flag) ? tgf::EventType::KeyDown
                                                                : tgf::EventType::KeyUp);
    event.mods = tgf::modifiers(native.modifierFlags);
    event.key = key;
    event.scancode = native.keyCode;
    [self send:event];
}

- (void)insertText:(id)string replacementRange:(NSRange)range {
    if (![self inputAllowed]) return;
    NSString* text = [string isKindOfClass:[NSAttributedString class]]
                         ? static_cast<NSAttributedString*>(string).string
                         : static_cast<NSString*>(string);
    const BOOL composing = _marked != nil;
    _marked = nil;
    // Control and function keys arrive as KeyDown instead.
    NSMutableString* clean = [NSMutableString string];
    for (NSUInteger i = 0; i < text.length; ++i) {
        const unichar c = [text characterAtIndex:i];
        if (c >= 32 && c != 127 && !(c >= 0xF700 && c <= 0xF8FF))
            [clean appendFormat:@"%C", c];
    }
    tgf::Window::Impl* impl = _impl;
    impl->enter();
    if (clean.length) {
        const char* utf8 = clean.UTF8String;
        tgf::Event event = tgf::make_event(tgf::EventType::Text);
        event.text = utf8 ? utf8 : "";
        tgf::emit(*impl, event);
    }
    if (composing) tgf::emit(*impl, tgf::make_event(tgf::EventType::ImeEnd));
    impl->leave();
}

- (void)doCommandBySelector:(SEL)selector {
    // Keys such as Enter were already delivered; this also silences the beep.
}

- (void)setMarkedText:(id)string
        selectedRange:(NSRange)selected
     replacementRange:(NSRange)range {
    if (![self inputAllowed]) return;
    _marked = [string isKindOfClass:[NSAttributedString class]]
                  ? static_cast<NSAttributedString*>(string).string
                  : [static_cast<NSString*>(string) copy];
    const char* utf8 = _marked.UTF8String;
    tgf::Event event = tgf::make_event(tgf::EventType::ImeComposition);
    event.text = utf8 ? utf8 : "";
    event.ime_cursor = static_cast<int>(selected.location); // UTF-16 units
    [self send:event];
}

- (void)unmarkText {
    if (!_marked) return;
    _marked = nil;
    [self send:tgf::make_event(tgf::EventType::ImeEnd)];
}

- (BOOL)hasMarkedText { return _marked != nil; }
- (NSRange)markedRange {
    return _marked ? NSMakeRange(0, _marked.length) : NSMakeRange(NSNotFound, 0);
}
- (NSRange)selectedRange { return NSMakeRange(NSNotFound, 0); }
- (NSArray<NSAttributedStringKey>*)validAttributesForMarkedText { return @[]; }
- (NSAttributedString*)attributedSubstringForProposedRange:(NSRange)range
                                               actualRange:(NSRangePointer)actual {
    return nil;
}
- (NSUInteger)characterIndexForPoint:(NSPoint)point { return 0; }
- (NSRect)firstRectForCharacterRange:(NSRange)range actualRange:(NSRangePointer)actual {
    if (!_impl || !self.window) return NSZeroRect;
    const NSRect local = NSMakeRect(_impl->ime_position.x, _impl->ime_position.y, 1, 16);
    return [self.window convertRectToScreen:[self convertRect:local toView:nil]];
}

// ---- mouse, pen and wheel --------------------------------------------------

- (NSPoint)pixelsFor:(NSPoint)windowPoint {
    return [self convertPointToBacking:[self convertPoint:windowPoint fromView:nil]];
}

- (void)mouse:(NSEvent*)native type:(tgf::EventType)type button:(tgf::MouseButton)button {
    if (![self inputAllowed]) return;
    const NSPoint p = [self convertPoint:native.locationInWindow fromView:nil];
    const CGFloat scale = self.window ? self.window.backingScaleFactor : 1.0;
    tgf::Event event = tgf::make_event(type);
    event.mods = tgf::modifiers(native.modifierFlags);
    event.button = button;
    event.x = static_cast<int>(p.x * scale);
    event.y = static_cast<int>(p.y * scale);
    // A pen reports as a mouse with tablet data; deliver it as a pointer only.
    const bool pen = native.type != NSEventTypeMouseExited &&
                     native.subtype == NSEventSubtypeTabletPoint;
    if (pen) {
        event.type = type == tgf::EventType::MouseDown ? tgf::EventType::PointerDown
                     : type == tgf::EventType::MouseUp ? tgf::EventType::PointerUp
                                                  : tgf::EventType::PointerMove;
        event.button = tgf::MouseButton::None;
        event.pointer = tgf::PointerType::Pen;
        event.pressure = native.pressure;
        event.tilt_x = static_cast<float>(native.tilt.x * 90.0);
        event.tilt_y = static_cast<float>(-native.tilt.y * 90.0);
    }
    [self send:event];
}

- (void)mouseDown:(NSEvent*)native {
    if (![self inputAllowed]) return;
    if (_impl->kind == tgf::WindowKind::Borderless && _impl->hit_test) {
        const NSPoint p = [self pixelsFor:native.locationInWindow];
        tgf::Window::Impl* impl = _impl;
        impl->enter();
        const tgf::Hit hit = impl->hit_test(*impl->self, static_cast<int>(p.x),
                                            static_cast<int>(p.y), impl->user);
        impl->leave();
        if (!_impl) return;
        if (hit == tgf::Hit::Caption) {
            if (native.clickCount == 2)
                [self.window zoom:nil];
            else
                [self.window performWindowDragWithEvent:native];
            return;
        }
        if (hit == tgf::Hit::MaximizeButton) {
            [self.window zoom:nil];
            return;
        }
    }
    [self mouse:native type:tgf::EventType::MouseDown button:tgf::MouseButton::Left];
}
- (void)mouseUp:(NSEvent*)e { [self mouse:e type:tgf::EventType::MouseUp button:tgf::MouseButton::Left]; }
- (void)rightMouseDown:(NSEvent*)e {
    [self mouse:e type:tgf::EventType::MouseDown button:tgf::MouseButton::Right];
}
- (void)rightMouseUp:(NSEvent*)e {
    [self mouse:e type:tgf::EventType::MouseUp button:tgf::MouseButton::Right];
}
- (tgf::MouseButton)otherButton:(NSEvent*)e {
    return e.buttonNumber == 3 ? tgf::MouseButton::X1
           : e.buttonNumber == 4 ? tgf::MouseButton::X2
                                 : tgf::MouseButton::Middle;
}
- (void)otherMouseDown:(NSEvent*)e {
    [self mouse:e type:tgf::EventType::MouseDown button:[self otherButton:e]];
}
- (void)otherMouseUp:(NSEvent*)e {
    [self mouse:e type:tgf::EventType::MouseUp button:[self otherButton:e]];
}
- (void)mouseMoved:(NSEvent*)e {
    [self mouse:e type:tgf::EventType::MouseMove button:tgf::MouseButton::None];
}
- (void)mouseDragged:(NSEvent*)e { [self mouseMoved:e]; }
- (void)rightMouseDragged:(NSEvent*)e { [self mouseMoved:e]; }
- (void)otherMouseDragged:(NSEvent*)e { [self mouseMoved:e]; }
- (void)mouseExited:(NSEvent*)e { [self send:tgf::make_event(tgf::EventType::MouseLeave)]; }

- (void)updateTrackingAreas {
    [super updateTrackingAreas];
    for (NSTrackingArea* area in [self.trackingAreas copy]) [self removeTrackingArea:area];
    [self addTrackingArea:[[NSTrackingArea alloc]
                              initWithRect:NSZeroRect
                                   options:NSTrackingMouseMoved | NSTrackingMouseEnteredAndExited |
                                           NSTrackingActiveAlways | NSTrackingInVisibleRect
                                     owner:self
                                  userInfo:nil]];
}

- (void)scrollWheel:(NSEvent*)native {
    if (![self inputAllowed]) return;
    const NSPoint p = [self pixelsFor:native.locationInWindow];
    // Trackpads report points; about 40 points make one wheel notch.
    const CGFloat divisor = native.hasPreciseScrollingDeltas ? 40.0 : 1.0;
    tgf::Event event = tgf::make_event(tgf::EventType::Wheel);
    event.x = static_cast<int>(p.x);
    event.y = static_cast<int>(p.y);
    event.wheel_x = static_cast<float>(-native.scrollingDeltaX / divisor);
    event.wheel_y = static_cast<float>(native.scrollingDeltaY / divisor);
    [self send:event];
}

// ---- drag and drop ---------------------------------------------------------

- (NSDragOperation)draggingEntered:(id<NSDraggingInfo>)info {
    return [self inputAllowed] ? NSDragOperationCopy : NSDragOperationNone;
}

- (BOOL)performDragOperation:(id<NSDraggingInfo>)info {
    if (![self inputAllowed]) return NO;
    const NSPoint p = [self pixelsFor:info.draggingLocation];
    NSPasteboard* board = info.draggingPasteboard;
    tgf::Event event;
    event.x = static_cast<int>(p.x);
    event.y = static_cast<int>(p.y);

    NSArray<NSURL*>* files =
        [board readObjectsForClasses:@[ [NSURL class] ]
                             options:@{NSPasteboardURLReadingFileURLsOnlyKey : @YES}];
    tgf::Window::Impl* impl = _impl;
    impl->enter(); // the handler may close the window
    BOOL taken = NO;
    if (files.count) {
        for (NSURL* url in files) {
            const char* path = url.path.UTF8String;
            if (!path) continue;
            event.type = tgf::EventType::DropFile;
            event.text = path;
            tgf::emit(*impl, event);
            taken = YES;
        }
    } else if (NSString* text = [board stringForType:NSPasteboardTypeString]) {
        event.type = tgf::EventType::DropText;
        event.text = text.UTF8String;
        if (event.text) tgf::emit(*impl, event);
        taken = event.text != nullptr;
    }
    impl->leave();
    return taken;
}

@end

namespace tgf {

Window::~Window() { destroy(); }

bool Window::create(const WindowDesc& desc) noexcept {
    destroy();
    if (!NSThread.isMainThread) {
        TGF_REPORT(WindowCreationFailed, "macOS windows must be created on the main thread");
        return false;
    }
    @autoreleasepool {
        [NSApplication sharedApplication];
        const bool child = desc.kind == WindowKind::Child;
        NSView* parent = nil;
        if (child && desc.parent) {
            id object = (__bridge id)desc.parent;
            if ([object isKindOfClass:[NSView class]]) parent = object;
        }
        if (child && !parent) {
            TGF_REPORT(HostWindowMissing, "parent view %p", desc.parent);
            return false;
        }

        // Repair impossible sizes instead of failing.
        int width = desc.width, height = desc.height;
        if (width <= 0 || width > 16384) width = width <= 0 ? 640 : 16384;
        if (height <= 0 || height > 16384) height = height <= 0 ? 480 : 16384;
        if (width != desc.width || height != desc.height)
            TGF_REPORT(WindowSizeAdjusted, "asked %dx%d, using %dx%d", desc.width, desc.height,
                       width, height);

        Impl* owner = desc.owner ? desc.owner->impl_ : nullptr;
        if (owner && !owner->view) owner = nullptr;
        const bool modal = desc.modal && owner;
        if (desc.modal && !owner) TGF_REPORT(ModalWithoutOwner, "no open owner");

        Impl* impl = new (std::nothrow) Impl;
        if (!impl) {
            TGF_REPORT(OutOfMemory, "window state");
            return false;
        }
        impl->self = this;
        impl->clear_color = desc.clear_color;
        impl->kind = desc.kind;
        impl->user = desc.user;
        impl->owner = owner;
        impl_ = impl;

        CGFloat scale = cocoa::default_scale();
        if (parent.window) scale = parent.window.backingScaleFactor;
        if (owner && owner->window) scale = owner->window.backingScaleFactor;
        const CGFloat w = width / scale, h = height / scale;

        TgfView* view = [[TgfView alloc] initWithFrame:NSMakeRect(0, 0, w, h)];
        NSWindow* window = nil;
        @try {
            if (child) {
                const CGFloat x = desc.x / scale, y = desc.y / scale;
                view.frame = NSMakeRect(
                    x, parent.isFlipped ? y : parent.bounds.size.height - y - h, w, h);
                [parent addSubview:view];
            } else {
                NSWindowStyleMask style = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                                          NSWindowStyleMaskMiniaturizable |
                                          NSWindowStyleMaskResizable;
                if (desc.kind == WindowKind::Borderless)
                    style |= NSWindowStyleMaskFullSizeContentView;
                NSRect rect = NSMakeRect(0, 0, w, h);
                if (desc.use_position)
                    rect.origin = NSMakePoint(desc.x / scale,
                                              cocoa::primary_height() - desc.y / scale - h);
                if (desc.kind == WindowKind::Popup) {
                    window = [[NSPanel alloc]
                        initWithContentRect:rect
                                  styleMask:NSWindowStyleMaskBorderless |
                                            NSWindowStyleMaskNonactivatingPanel
                                    backing:NSBackingStoreBuffered
                                      defer:NO];
                    window.level = NSPopUpMenuWindowLevel;
                    window.hasShadow = YES;
                } else {
                    window = [[NSWindow alloc] initWithContentRect:rect
                                                         styleMask:style
                                                           backing:NSBackingStoreBuffered
                                                             defer:NO];
                    window.title = cocoa::to_ns(desc.title);
                    if (!desc.use_position) [window center];
                }
                window.releasedWhenClosed = NO;
                if (desc.kind == WindowKind::Borderless) {
                    window.titlebarAppearsTransparent = YES;
                    window.titleVisibility = NSWindowTitleHidden;
                    for (NSWindowButton button :
                         {NSWindowCloseButton, NSWindowMiniaturizeButton, NSWindowZoomButton})
                        [window standardWindowButton:button].hidden = YES;
                }
                window.acceptsMouseMovedEvents = YES;
                window.contentView = view;
            }
        } @catch (NSException* exception) {
            impl_ = nullptr;
            delete impl;
            TGF_REPORT(WindowCreationFailed, "%s",
                       exception.reason ? exception.reason.UTF8String : "unknown");
            return false;
        }
        impl->view = view;
        impl->window = window;
        view->_impl = impl;
        g_windows.push_back(impl);

        const NSSize pixels = [view convertSizeToBacking:view.bounds.size];
        const auto start = [&](detail::Renderer* renderer) {
            if (renderer && !renderer->resize(static_cast<int>(pixels.width),
                                              static_cast<int>(pixels.height))) {
                delete renderer;
                renderer = nullptr;
            }
            return renderer;
        };
        void* target = (__bridge void*)view;
        const bool gpu_wanted = desc.backend != Backend::Cpu;
        if (gpu_wanted) {
            impl->renderer = start(detail::create_gpu_renderer(target));
            if (!impl->renderer) impl->renderer = start(detail::create_gpu_renderer(target));
        }
        const bool gpu_failed = gpu_wanted && !impl->renderer;
        if (!impl->renderer) impl->renderer = start(detail::create_cpu_renderer(target));
        if (!impl->renderer) {
            destroy();
            TGF_REPORT(NoRenderer, "view %.0fx%.0f", pixels.width, pixels.height);
            return false;
        }
        if (gpu_failed) TGF_REPORT(GpuUnavailable, "Metal did not start");

        if (desc.accept_drops)
            [view registerForDraggedTypes:@[ NSPasteboardTypeFileURL, NSPasteboardTypeString ]];
        // Events start only once the window is fully built.
        impl->hit_test = desc.hit_test;
        impl->handler = desc.on_event;
        if (modal) {
            impl->modal = true;
            ++owner->blocked;
        }
        if (window) window.delegate = view;

        if (desc.visible) {
            if (window) {
                if (owner && owner->window) [owner->window addChildWindow:window
                                                                  ordered:NSWindowAbove];
                if (desc.kind == WindowKind::Popup) {
                    [window orderFront:nil];
                } else {
                    [window makeFirstResponder:view];
                    [window makeKeyAndOrderFront:nil]; // may run the handler
                    [NSApp activateIgnoringOtherApps:YES];
                }
            }
            if (impl_ == impl && impl->view) impl->draw();
        } else if (window) {
            [window makeFirstResponder:view];
        }
        return true;
    }
}

void Window::destroy() noexcept {
    Impl* impl = impl_;
    if (!impl) return;
    impl_ = nullptr;
    impl->handler = nullptr;
    impl->hit_test = nullptr;
    impl->enter();
    impl->dead = true;
    @autoreleasepool {
        close_native(*impl);
    }
    impl->leave();
}

bool Window::render() noexcept {
    if (!is_open()) return false;
    @autoreleasepool {
        return impl_->draw();
    }
}

void Window::invalidate() noexcept {
    if (!is_open() || impl_->redraw_queued) return;
    impl_->redraw_queued = true;
    TgfView* view = impl_->view; // the block keeps the view alive
    dispatch_async(dispatch_get_main_queue(), ^{
        if (Window::Impl* impl = view->_impl) {
            impl->redraw_queued = false;
            impl->draw();
        }
    });
}

void Window::set_clear_color(Color color) noexcept {
    if (!impl_) return;
    impl_->clear_color = color;
    invalidate();
}

void Window::set_ime_position(int x, int y) noexcept {
    if (!is_open()) return;
    const CGFloat s = scale();
    impl_->ime_position = NSMakePoint(x / s, y / s);
    [impl_->view.inputContext invalidateCharacterCoordinates];
}

bool Window::poll() noexcept {
    platform::poll();
    return is_open();
}

void Window::run() noexcept {
    while (is_open() && platform::wait(-1)) {
    }
}

bool Window::is_open() const noexcept { return impl_ && impl_->view; }

float Window::scale() const noexcept {
    if (!is_open()) return 1.0f;
    NSWindow* window = impl_->view.window;
    return static_cast<float>(window ? window.backingScaleFactor : 1.0);
}

int Window::refresh_rate() const noexcept {
    if (!is_open()) return 0;
    NSScreen* screen = impl_->view.window.screen;
    if (!screen) screen = NSScreen.mainScreen;
    NSNumber* id_number = screen.deviceDescription[@"NSScreenNumber"];
    if (!id_number) return 0;
    CGDisplayModeRef mode = CGDisplayCopyDisplayMode(id_number.unsignedIntValue);
    if (!mode) return 0;
    const double hz = CGDisplayModeGetRefreshRate(mode);
    CGDisplayModeRelease(mode);
    return static_cast<int>(hz + 0.5);
}

void* Window::native_handle() const noexcept {
    return is_open() ? (__bridge void*)impl_->view : nullptr;
}

Backend Window::backend() const noexcept {
    return impl_ && impl_->renderer ? impl_->renderer->backend() : Backend::Auto;
}

const char* Window::backend_name() const noexcept {
    return impl_ && impl_->renderer ? impl_->renderer->name() : "none";
}

} // namespace tgf
