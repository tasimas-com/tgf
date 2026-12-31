#include "platform/x11/x11_common.h"

#include <X11/cursorfont.h>
#include <dlfcn.h>
#include <unistd.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <new>
#include <vector>

#include "render/renderer.h"

namespace tgf {

struct Window::Impl {
    Window* self = nullptr;
    ::Window xid = 0; // 0 once the native window is closed
    ::Window parent = 0;
    Impl* owner = nullptr;
    detail::Renderer* renderer = nullptr;
    XIC ic = nullptr;
    EventHandler handler = nullptr;
    HitTest hit_test = nullptr;
    void* user = nullptr;
    Color clear_color{};
    WindowKind kind = WindowKind::Normal;
    bool modal = false;
    bool mapped = false;
    bool dirty = false;
    bool composing = false;
    bool maximize_pressed = false;
    int blocked = 0; // open modal dialogs
    int depth = 0;   // nested handler calls
    bool dead = false;
    int width = 0, height = 0, x = 0, y = 0;
    Time caption_click = 0;
    unsigned char keys_down[32] = {};
    std::u32string preedit;
    int caret = 0;
    XPoint spot{};
    XICCallback preedit_callbacks[4]{};

    bool draw() noexcept;
    void enter() noexcept { ++depth; }
    void leave() noexcept {
        if (--depth == 0 && dead) delete this;
    }
};

namespace x11 {
namespace {

std::vector<Window::Impl*> g_windows;
int g_block_all = 0;
float g_scale = 0; // 0: not read yet

Window::Impl* find(::Window id) noexcept {
    for (Window::Impl* w : g_windows)
        if (w->xid == id) return w;
    return nullptr;
}

bool emit(Window::Impl& impl, const Event& event) noexcept {
    if (!impl.handler || impl.dead) return false;
    impl.enter();
    bool consumed = false;
    try {
        consumed = impl.handler(*impl.self, event, impl.user);
    } catch (...) {
        TGF_REPORT(CallbackThrew, "while handling %s", event_name(event.type));
    }
    impl.leave();
    return consumed;
}

std::uint8_t modifiers(unsigned state) noexcept {
    std::uint8_t mods = 0;
    if (state & ShiftMask) mods |= ModShift;
    if (state & ControlMask) mods |= ModCtrl;
    if (state & Mod1Mask) mods |= ModAlt;
    if (state & Mod4Mask) mods |= ModSuper;
    return mods;
}

Event make_event(EventType type, unsigned state = 0) noexcept {
    Event event;
    event.type = type;
    event.mods = modifiers(state);
    return event;
}

int key_of(Display* dpy, XKeyEvent& e) noexcept {
    const auto code = static_cast<KeyCode>(e.keycode);
    KeySym sym = XkbKeycodeToKeysym(dpy, code, XkbGroupForCoreState(e.state), 0);
    switch (sym) {
    case XK_BackSpace: return key::Backspace;
    case XK_Tab: case XK_ISO_Left_Tab: return key::Tab;
    case XK_Return: case XK_KP_Enter: return key::Enter;
    case XK_Escape: return key::Escape;
    case XK_space: return key::Space;
    case XK_Page_Up: return key::PageUp;
    case XK_Page_Down: return key::PageDown;
    case XK_End: return key::End;
    case XK_Home: return key::Home;
    case XK_Left: return key::Left;
    case XK_Up: return key::Up;
    case XK_Right: return key::Right;
    case XK_Down: return key::Down;
    case XK_Delete: return key::Delete;
    case XK_Shift_L: case XK_Shift_R: return 0x10;
    case XK_Control_L: case XK_Control_R: return 0x11;
    case XK_Alt_L: case XK_Alt_R: case XK_Meta_L: case XK_Meta_R: return 0x12;
    case XK_Super_L: case XK_Super_R: return 0x5B;
    default: break;
    }
    if (sym >= XK_F1 && sym <= XK_F12) return key::F1 + static_cast<int>(sym - XK_F1);
    // AZERTY and similar layouts put digits on the shifted level.
    const KeySym shifted = XkbKeycodeToKeysym(dpy, code, XkbGroupForCoreState(e.state), 1);
    if (shifted >= XK_0 && shifted <= XK_9) return static_cast<int>(shifted);
    if (sym >= XK_0 && sym <= XK_9) return static_cast<int>(sym);
    if (!(sym >= XK_a && sym <= XK_z)) sym = XkbKeycodeToKeysym(dpy, code, 0, 0);
    if (sym >= XK_a && sym <= XK_z) return 'A' + static_cast<int>(sym - XK_a);
    // Non-Latin layouts: fall back to the US position (Linux key codes).
    static constexpr char kRows[3][11] = {"QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM"};
    static constexpr unsigned kStart[3] = {24, 38, 52};
    for (int row = 0; row < 3; ++row)
        if (e.keycode >= kStart[row] && e.keycode < kStart[row] + std::strlen(kRows[row]))
            return kRows[row][e.keycode - kStart[row]];
    return 0;
}

void send_text(Window::Impl& impl, const char* bytes, int length) noexcept {
    std::string clean; // control characters arrive as KeyDown instead
    for (int i = 0; i < length; ++i) {
        const auto c = static_cast<unsigned char>(bytes[i]);
        if (c >= 32 && c != 127) clean += static_cast<char>(c);
    }
    if (clean.empty()) return;
    Event event = make_event(EventType::Text);
    event.text = clean.c_str();
    emit(impl, event);
}

void key_press(Connection& c, Window::Impl& impl, XKeyEvent& e) noexcept {
    impl.enter();
    bool consumed = false;
    if (e.keycode) { // 0: text committed by the input method
        const unsigned index = e.keycode & 255;
        Event event = make_event(EventType::KeyDown, e.state);
        event.key = key_of(c.dpy, e);
        event.scancode = static_cast<int>(e.keycode);
        event.repeat = (impl.keys_down[index / 8] >> (index % 8)) & 1;
        impl.keys_down[index / 8] |= static_cast<unsigned char>(1u << (index % 8));
        // The X state does not include a modifier in its own press.
        if (event.key == 0x10) event.mods |= ModShift;
        if (event.key == 0x11) event.mods |= ModCtrl;
        if (event.key == 0x12) event.mods |= ModAlt;
        if (event.key == 0x5B) event.mods |= ModSuper;
        consumed = emit(impl, event);
    }
    if (!consumed && impl.xid) {
        char buffer[64];
        std::string large;
        char* text = buffer;
        int length = 0;
        if (impl.ic) {
            KeySym sym = 0;
            Status status = 0;
            length = Xutf8LookupString(impl.ic, &e, buffer, sizeof(buffer), &sym, &status);
            if (status == XBufferOverflow) {
                large.resize(static_cast<std::size_t>(length));
                text = large.data();
                length = Xutf8LookupString(impl.ic, &e, text, length, &sym, &status);
            }
            if (status != XLookupChars && status != XLookupBoth) length = 0;
            send_text(impl, text, length);
        } else { // no input method: Latin-1 from the keyboard
            length = XLookupString(&e, buffer, sizeof(buffer), nullptr, nullptr);
            std::string utf8;
            for (int i = 0; i < length; ++i)
                append_utf8(utf8, static_cast<unsigned char>(buffer[i]));
            send_text(impl, utf8.c_str(), static_cast<int>(utf8.size()));
        }
    }
    impl.leave();
}

void composition(Window::Impl& impl) noexcept {
    std::string utf8;
    int cursor = 0; // UTF-16 units, as on the other platforms
    for (std::size_t i = 0; i < impl.preedit.size(); ++i) {
        append_utf8(utf8, impl.preedit[i]);
        if (static_cast<int>(i) < impl.caret) cursor += impl.preedit[i] >= 0x10000 ? 2 : 1;
    }
    Event event = make_event(EventType::ImeComposition);
    event.text = utf8.c_str();
    event.ime_cursor = cursor;
    emit(impl, event);
}

int preedit_start(XIC, XPointer data, XPointer) {
    auto& impl = *reinterpret_cast<Window::Impl*>(data);
    impl.preedit.clear();
    impl.composing = true;
    return -1; // no length limit
}

int preedit_done(XIC, XPointer data, XPointer) {
    auto& impl = *reinterpret_cast<Window::Impl*>(data);
    impl.preedit.clear();
    if (!impl.composing) return 0;
    impl.composing = false;
    emit(impl, make_event(EventType::ImeEnd));
    return 0;
}

int preedit_draw(XIC, XPointer data, XPointer call) {
    auto& impl = *reinterpret_cast<Window::Impl*>(data);
    const auto* draw = reinterpret_cast<XIMPreeditDrawCallbackStruct*>(call);
    const auto size = static_cast<int>(impl.preedit.size());
    const int first = std::clamp(draw->chg_first, 0, size);
    const int length = std::clamp(draw->chg_length, 0, size - first);
    std::u32string insert;
    if (draw->text && !draw->text->encoding_is_wchar && draw->text->string.multi_byte) {
        const auto* p = reinterpret_cast<const unsigned char*>(draw->text->string.multi_byte);
        while (*p) { // the locale is UTF-8
            const int extra = *p >= 0xF0 ? 3 : *p >= 0xE0 ? 2 : *p >= 0xC0 ? 1 : 0;
            char32_t code = *p++ & (extra ? 0x3F >> extra : 0x7F);
            for (int i = 0; i < extra && *p; ++i) code = (code << 6) | (*p++ & 0x3F);
            insert += code;
        }
    } else if (draw->text && draw->text->encoding_is_wchar && draw->text->string.wide_char) {
        for (const wchar_t* p = draw->text->string.wide_char; *p; ++p)
            insert += static_cast<char32_t>(*p);
    }
    impl.preedit.replace(static_cast<std::size_t>(first), static_cast<std::size_t>(length),
                         insert);
    impl.caret = draw->caret;
    composition(impl);
    return 0;
}

int preedit_caret(XIC, XPointer data, XPointer call) {
    auto& impl = *reinterpret_cast<Window::Impl*>(data);
    auto* caret = reinterpret_cast<XIMPreeditCaretCallbackStruct*>(call);
    if (caret->direction == XIMAbsolutePosition) {
        impl.caret = caret->position;
        composition(impl);
    }
    caret->position = impl.caret;
    return 0;
}

XIC create_input_context(Connection& c, Window::Impl& impl) noexcept {
    if (!c.im) return nullptr;
    XIMStyles* styles = nullptr;
    bool callbacks = false;
    if (!XGetIMValues(c.im, XNQueryInputStyle, &styles, nullptr) && styles) {
        for (unsigned short i = 0; i < styles->count_styles; ++i)
            callbacks |= styles->supported_styles[i] == (XIMPreeditCallbacks | XIMStatusNothing);
        XFree(styles);
    }
    if (callbacks) { // TGF draws the composition text itself
        const auto data = reinterpret_cast<XPointer>(&impl);
        impl.preedit_callbacks[0] = {data, preedit_start};
        impl.preedit_callbacks[1] = {data, preedit_done};
        impl.preedit_callbacks[2] = {data, preedit_draw};
        impl.preedit_callbacks[3] = {data, preedit_caret};
        XVaNestedList list = XVaCreateNestedList(
            0, XNPreeditStartCallback, &impl.preedit_callbacks[0], XNPreeditDoneCallback,
            &impl.preedit_callbacks[1], XNPreeditDrawCallback, &impl.preedit_callbacks[2],
            XNPreeditCaretCallback, &impl.preedit_callbacks[3], nullptr);
        XIC ic = XCreateIC(c.im, XNInputStyle, XIMPreeditCallbacks | XIMStatusNothing,
                           XNClientWindow, impl.xid, XNPreeditAttributes, list, nullptr);
        XFree(list);
        if (ic) return ic;
    }
    return XCreateIC(c.im, XNInputStyle, XIMPreeditNothing | XIMStatusNothing, XNClientWindow,
                     impl.xid, nullptr);
}

void send_to_root(Connection& c, ::Window window, Atom type, long a, long b, long d, long e,
                  long f) noexcept {
    XEvent m{};
    m.xclient.type = ClientMessage;
    m.xclient.window = window;
    m.xclient.message_type = type;
    m.xclient.format = 32;
    const long values[5] = {a, b, d, e, f};
    std::copy(values, values + 5, m.xclient.data.l);
    XSendEvent(c.dpy, c.root, False, SubstructureNotifyMask | SubstructureRedirectMask, &m);
}

void toggle_maximize(Connection& c, Window::Impl& impl) noexcept {
    send_to_root(c, impl.xid, c.atoms.net_state, 2 /* toggle */,
                 static_cast<long>(c.atoms.net_max_h), static_cast<long>(c.atoms.net_max_v), 1, 0);
}

// Borderless windows ask the window manager to move or resize them, so snapping
// and tiling keep working. Returns true if the click was used for that.
bool borderless_press(Connection& c, Window::Impl& impl, XButtonEvent& e) noexcept {
    const int border = static_cast<int>(6 * scale());
    const bool left = e.x < border, right = e.x >= impl.width - border;
    const bool top = e.y < border, bottom = e.y >= impl.height - border;
    int direction = -1; // _NET_WM_MOVERESIZE values
    if (top && left) direction = 0;
    else if (top && right) direction = 2;
    else if (bottom && right) direction = 4;
    else if (bottom && left) direction = 6;
    else if (top) direction = 1;
    else if (right) direction = 3;
    else if (bottom) direction = 5;
    else if (left) direction = 7;
    else if (impl.hit_test) {
        const Hit hit = impl.hit_test(*impl.self, e.x, e.y, impl.user);
        if (!impl.xid) return true;
        if (hit == Hit::MaximizeButton) {
            impl.maximize_pressed = true;
            return true;
        }
        if (hit != Hit::Caption) return false;
        if (e.time - impl.caption_click < 400) {
            impl.caption_click = 0;
            toggle_maximize(c, impl);
            return true;
        }
        impl.caption_click = e.time;
        direction = 8;
    } else {
        return false;
    }
    XUngrabPointer(c.dpy, e.time);
    send_to_root(c, impl.xid, c.atoms.net_moveresize, e.x_root, e.y_root, direction, 1, 1);
    return true;
}

void button(Connection& c, Window::Impl& impl, XButtonEvent& e, bool down) noexcept {
    if (e.button >= 4 && e.button <= 7) { // wheel steps arrive as buttons
        if (!down) return;
        Event event = make_event(EventType::Wheel, e.state);
        event.x = e.x;
        event.y = e.y;
        if (e.button <= 5) event.wheel_y = e.button == 4 ? 1.0f : -1.0f;
        else event.wheel_x = e.button == 6 ? -1.0f : 1.0f;
        emit(impl, event);
        return;
    }
    if (impl.kind == WindowKind::Borderless && e.button == 1) {
        if (down && borderless_press(c, impl, e)) return;
        if (!down && impl.maximize_pressed) {
            impl.maximize_pressed = false;
            toggle_maximize(c, impl);
            return;
        }
    }
    Event event = make_event(down ? EventType::MouseDown : EventType::MouseUp, e.state);
    event.button = e.button == 1   ? MouseButton::Left
                   : e.button == 2 ? MouseButton::Middle
                   : e.button == 3 ? MouseButton::Right
                   : e.button == 8 ? MouseButton::X1
                                   : MouseButton::X2;
    event.x = e.x;
    event.y = e.y;
    emit(impl, event);
}

void configure(Connection& c, Window::Impl& impl, const XConfigureEvent& e) noexcept {
    impl.enter();
    if (e.width != impl.width || e.height != impl.height) {
        impl.width = e.width;
        impl.height = e.height;
        if (impl.renderer) impl.renderer->resize(e.width, e.height);
        impl.dirty = true;
        Event event = make_event(EventType::Resized);
        event.width = e.width;
        event.height = e.height;
        emit(impl, event);
    }
    int x = 0, y = 0;
    ::Window child = 0;
    if (impl.xid && XTranslateCoordinates(c.dpy, impl.xid, c.root, 0, 0, &x, &y, &child) &&
        (x != impl.x || y != impl.y)) {
        impl.x = x;
        impl.y = y;
        Event event = make_event(EventType::Moved);
        event.x = x;
        event.y = y;
        emit(impl, event);
    }
    impl.leave();
}

// `destroyed`: the X window is already gone (a plugin host closed its window).
void close_native(Window::Impl& impl, bool destroyed) noexcept {
    if (!impl.xid) return;
    Connection* c = connection();
    const std::vector<Window::Impl*> all = g_windows;
    for (Window::Impl* other : all)
        if (other != &impl && other->xid && (other->owner == &impl || other->parent == impl.xid))
            close_native(*other, false);
    g_windows.erase(std::remove(g_windows.begin(), g_windows.end(), &impl), g_windows.end());
    const ::Window id = impl.xid;
    impl.xid = 0;
    delete impl.renderer;
    impl.renderer = nullptr;
    if (impl.ic) XDestroyIC(impl.ic);
    impl.ic = nullptr;
    if (c && !destroyed) XDestroyWindow(c->dpy, id);
    Window::Impl* owner = impl.owner;
    impl.owner = nullptr;
    if (impl.modal && owner && owner->xid) --owner->blocked;
    if (c) XFlush(c->dpy);
}

float read_scale(Connection& c) noexcept {
    Atom type = 0;
    int format = 0;
    unsigned long count = 0, left = 0;
    unsigned char* data = nullptr;
    float result = 1.0f;
    if (XGetWindowProperty(c.dpy, c.root, c.atoms.resource_manager, 0, 1 << 16, False, XA_STRING,
                           &type, &format, &count, &left, &data) == Success &&
        data) {
        if (const char* at = std::strstr(reinterpret_cast<const char*>(data), "Xft.dpi:")) {
            const float dpi = std::strtof(at + 8, nullptr);
            if (dpi >= 48 && dpi <= 960) result = dpi / 96.0f;
        }
        XFree(data);
    }
    return result;
}

} // namespace

float scale() noexcept {
    Connection* c = connection();
    if (g_scale <= 0 && c) g_scale = read_scale(*c);
    return g_scale > 0 ? g_scale : 1.0f;
}

void scale_changed() noexcept {
    const float before = scale();
    g_scale = 0;
    if (scale() == before) return;
    const std::vector<Window::Impl*> all = g_windows;
    for (Window::Impl* w : all) w->enter();
    for (Window::Impl* w : all) {
        Event event = make_event(EventType::DpiChanged);
        event.scale = g_scale;
        if (w->xid) emit(*w, event);
    }
    for (Window::Impl* w : all) w->leave();
}

bool has_windows() noexcept { return !g_windows.empty(); }

bool accepts_input(::Window id) noexcept {
    const Window::Impl* w = find(id);
    return w && !w->blocked && !g_block_all;
}

void block_window(::Window id, bool block) noexcept {
    if (Window::Impl* w = find(id)) w->blocked += block ? 1 : -1;
}

void block_all(bool block) noexcept { g_block_all += block ? 1 : -1; }

void drop(::Window id, EventType type, const char* text, int x, int y) noexcept {
    Window::Impl* w = find(id);
    if (!w) return;
    Event event = make_event(type);
    event.text = text;
    event.x = x;
    event.y = y;
    emit(*w, event);
}

void flush_redraws() noexcept {
    for (std::size_t i = 0; i < g_windows.size(); ++i) {
        Window::Impl* w = g_windows[i];
        if (!w->dirty) continue;
        w->dirty = false;
        if (w->mapped) w->draw();
    }
}

void window_event(XEvent& e) noexcept {
    Connection* c = connection();
    if (!c) return;
    if (c->xkb_event >= 0 && e.type == c->xkb_event) {
        const auto& xkb = reinterpret_cast<const XkbEvent&>(e);
        if (xkb.any.xkb_type != XkbStateNotify) return;
        ::Window focused = 0;
        int revert = 0;
        XGetInputFocus(c->dpy, &focused, &revert);
        if (Window::Impl* w = find(focused)) emit(*w, make_event(EventType::InputLanguageChanged));
        return;
    }
    if (e.type == MappingNotify) {
        XRefreshKeyboardMapping(&e.xmapping);
        return;
    }
    Window::Impl* impl = find(e.xany.window);
    if (!impl) return;
    const bool input = !impl->blocked && !g_block_all;
    impl->enter();
    switch (e.type) {
    case Expose:
        if (e.xexpose.count == 0) impl->dirty = true;
        break;
    case MapNotify:
        impl->mapped = true;
        impl->dirty = true;
        break;
    case UnmapNotify: impl->mapped = false; break;
    case DestroyNotify: close_native(*impl, true); break;
    case ConfigureNotify: configure(*c, *impl, e.xconfigure); break;
    case FocusIn:
    case FocusOut:
        if (e.xfocus.mode == NotifyGrab || e.xfocus.mode == NotifyUngrab ||
            e.xfocus.detail == NotifyPointer)
            break;
        if (impl->ic) e.type == FocusIn ? XSetICFocus(impl->ic) : XUnsetICFocus(impl->ic);
        std::memset(impl->keys_down, 0, sizeof(impl->keys_down));
        emit(*impl, make_event(e.type == FocusIn ? EventType::FocusGained : EventType::FocusLost));
        break;
    case KeyPress:
        if (input) key_press(*c, *impl, e.xkey);
        break;
    case KeyRelease: {
        const unsigned index = e.xkey.keycode & 255;
        impl->keys_down[index / 8] &= static_cast<unsigned char>(~(1u << (index % 8)));
        if (!input) break;
        Event event = make_event(EventType::KeyUp, e.xkey.state);
        event.key = key_of(c->dpy, e.xkey);
        event.scancode = static_cast<int>(e.xkey.keycode);
        emit(*impl, event);
        break;
    }
    case ButtonPress:
    case ButtonRelease:
        if (input) button(*c, *impl, e.xbutton, e.type == ButtonPress);
        break;
    case MotionNotify: {
        if (!input) break;
        Event event = make_event(EventType::MouseMove, e.xmotion.state);
        event.x = e.xmotion.x;
        event.y = e.xmotion.y;
        emit(*impl, event);
        break;
    }
    case LeaveNotify:
        if (input && e.xcrossing.mode == NotifyNormal)
            emit(*impl, make_event(EventType::MouseLeave));
        break;
    case ClientMessage:
        if (e.xclient.message_type != c->atoms.wm_protocols) break;
        if (static_cast<Atom>(e.xclient.data.l[0]) == c->atoms.net_ping) {
            XEvent reply = e;
            reply.xclient.window = c->root;
            XSendEvent(c->dpy, c->root, False,
                       SubstructureNotifyMask | SubstructureRedirectMask, &reply);
        } else if (static_cast<Atom>(e.xclient.data.l[0]) == c->atoms.wm_delete && input) {
            if (!emit(*impl, make_event(EventType::CloseRequested)) && !impl->dead)
                close_native(*impl, false);
        }
        break;
    default: break;
    }
    impl->leave();
}

} // namespace x11

bool Window::Impl::draw() noexcept {
    x11::Connection* c = x11::connection();
    if (!renderer || !xid || !c) return false;
    if (renderer->clear_and_present(clear_color)) return true;
    if (renderer->backend() != Backend::Cpu) {
        // Repair: the graphics driver failed, keep the window alive on the CPU.
        delete renderer;
        x11::NativeTarget target{c->dpy, xid, DefaultVisual(c->dpy, c->screen),
                                 DefaultDepth(c->dpy, c->screen)};
        renderer = detail::create_cpu_renderer(&target);
        if (renderer && renderer->resize(width, height) &&
            renderer->clear_and_present(clear_color)) {
            TGF_REPORT(GpuLost, "switched to the CPU renderer");
            return true;
        }
    }
    TGF_REPORT(FrameNotShown, "renderer %s", renderer ? renderer->name() : "none");
    return false;
}

Window::~Window() { destroy(); }

bool Window::create(const WindowDesc& desc) noexcept {
    destroy();
    x11::Connection* c = x11::connection();
    if (!c) {
        const char* name = std::getenv("DISPLAY");
        TGF_REPORT(PlatformInitFailed, "cannot open the X11 display '%s' (is DISPLAY set?)",
                   name ? name : "");
        return false;
    }
    Display* dpy = c->dpy;
    const bool child = desc.kind == WindowKind::Child;
    const auto parent = static_cast<::Window>(reinterpret_cast<std::uintptr_t>(desc.parent));
    if (child) {
        XWindowAttributes attributes;
        if (!parent || !XGetWindowAttributes(dpy, parent, &attributes)) {
            TGF_REPORT(HostWindowMissing, "parent window 0x%lx", parent);
            return false;
        }
    }

    // Repair impossible sizes instead of failing.
    int width = desc.width, height = desc.height;
    if (width <= 0 || width > 16384) width = width <= 0 ? 640 : 16384;
    if (height <= 0 || height > 16384) height = height <= 0 ? 480 : 16384;
    if (width != desc.width || height != desc.height)
        TGF_REPORT(WindowSizeAdjusted, "asked %dx%d, using %dx%d", desc.width, desc.height, width,
                   height);

    Impl* owner = desc.owner ? desc.owner->impl_ : nullptr;
    if (owner && !owner->xid) owner = nullptr;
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
    impl->parent = child ? parent : 0;
    impl->width = width;
    impl->height = height;
    impl_ = impl;

    const int screen_w = DisplayWidth(dpy, c->screen), screen_h = DisplayHeight(dpy, c->screen);
    const int x = desc.use_position || child ? desc.x : std::max(0, (screen_w - width) / 2);
    const int y = desc.use_position || child ? desc.y : std::max(0, (screen_h - height) / 2);

    XSetWindowAttributes attributes{};
    attributes.background_pixmap = 0; // the renderer paints every pixel: no flicker
    attributes.border_pixel = 0;
    attributes.colormap = DefaultColormap(dpy, c->screen);
    attributes.bit_gravity = NorthWestGravity;
    attributes.override_redirect = desc.kind == WindowKind::Popup;
    attributes.event_mask = ExposureMask | StructureNotifyMask | FocusChangeMask | KeyPressMask |
                            KeyReleaseMask | ButtonPressMask | ButtonReleaseMask |
                            PointerMotionMask | LeaveWindowMask;
    impl->xid = XCreateWindow(dpy, child ? parent : c->root, x, y, static_cast<unsigned>(width),
                              static_cast<unsigned>(height), 0, DefaultDepth(dpy, c->screen),
                              InputOutput, DefaultVisual(dpy, c->screen),
                              CWBackPixmap | CWBorderPixel | CWColormap | CWBitGravity |
                                  CWOverrideRedirect | CWEventMask,
                              &attributes);
    XSync(dpy, False);
    XWindowAttributes created;
    if (!impl->xid || !XGetWindowAttributes(dpy, impl->xid, &created)) {
        impl->xid = 0;
        destroy();
        TGF_REPORT(WindowCreationFailed, "the X server refused a %dx%d window", width, height);
        return false;
    }
    x11::g_windows.push_back(impl);

    if (!child && desc.kind != WindowKind::Popup) {
        Atom protocols[2] = {c->atoms.wm_delete, c->atoms.net_ping};
        XSetWMProtocols(dpy, impl->xid, protocols, 2);
        const std::string title = x11::to_utf8(desc.title);
        XStoreName(dpy, impl->xid, title.c_str());
        XChangeProperty(dpy, impl->xid, c->atoms.net_name, c->atoms.utf8, 8, PropModeReplace,
                        reinterpret_cast<const unsigned char*>(title.data()),
                        static_cast<int>(title.size()));
        char instance[] = "tgf", klass[] = "TGF";
        XClassHint hint{instance, klass};
        XSetClassHint(dpy, impl->xid, &hint);
        const long pid = getpid();
        XChangeProperty(dpy, impl->xid, c->atoms.net_pid, XA_CARDINAL, 32, PropModeReplace,
                        reinterpret_cast<const unsigned char*>(&pid), 1);
        XSizeHints size{};
        size.flags = desc.use_position ? USPosition | PPosition : PPosition;
        size.x = x;
        size.y = y;
        XSetWMNormalHints(dpy, impl->xid, &size);
        if (desc.kind == WindowKind::Borderless) {
            const long hints[5] = {2 /* decorations field */, 0, 0 /* none */, 0, 0};
            XChangeProperty(dpy, impl->xid, c->atoms.motif_hints, c->atoms.motif_hints, 32,
                            PropModeReplace, reinterpret_cast<const unsigned char*>(hints), 5);
        }
        if (owner) XSetTransientForHint(dpy, impl->xid, owner->xid);
        if (modal) {
            XChangeProperty(dpy, impl->xid, c->atoms.net_type, XA_ATOM, 32, PropModeReplace,
                            reinterpret_cast<const unsigned char*>(&c->atoms.net_type_dialog), 1);
            XChangeProperty(dpy, impl->xid, c->atoms.net_state, XA_ATOM, 32, PropModeReplace,
                            reinterpret_cast<const unsigned char*>(&c->atoms.net_modal), 1);
        }
    }
    if (desc.kind != WindowKind::Popup) {
        impl->ic = x11::create_input_context(*c, *impl);
        if (impl->ic) {
            long extra = 0;
            if (!XGetICValues(impl->ic, XNFilterEvents, &extra, nullptr) && extra)
                XSelectInput(dpy, impl->xid, attributes.event_mask | extra);
        }
    }

    x11::NativeTarget target{dpy, impl->xid, DefaultVisual(dpy, c->screen),
                             DefaultDepth(dpy, c->screen)};
    const auto start = [&](detail::Renderer* renderer) {
        if (renderer && !renderer->resize(width, height)) {
            delete renderer;
            renderer = nullptr;
        }
        return renderer;
    };
    const bool gpu_wanted = desc.backend != Backend::Cpu;
    if (gpu_wanted) impl->renderer = start(detail::create_gpu_renderer(&target));
    const bool gpu_failed = gpu_wanted && !impl->renderer;
    if (!impl->renderer) impl->renderer = start(detail::create_cpu_renderer(&target));
    if (!impl->renderer) {
        destroy();
        TGF_REPORT(NoRenderer, "window %dx%d", width, height);
        return false;
    }
    if (gpu_failed) TGF_REPORT(GpuUnavailable, "OpenGL did not start (is libGL installed?)");
    if (std::strcmp(impl->renderer->name(), "opengl-software") == 0)
        TGF_REPORT(SoftwareGpu, "OpenGL is emulated by the processor");

    if (desc.accept_drops) {
        const Atom version = 5;
        XChangeProperty(dpy, impl->xid, c->atoms.xdnd_aware, XA_ATOM, 32, PropModeReplace,
                        reinterpret_cast<const unsigned char*>(&version), 1);
    }
    // Events start only once the window is fully built.
    impl->hit_test = desc.hit_test;
    impl->handler = desc.on_event;
    if (modal) {
        impl->modal = true;
        ++owner->blocked;
    }
    if (desc.visible) {
        XMapRaised(dpy, impl->xid);
        impl->dirty = true;
    }
    XSync(dpy, False);
    return true;
}

void Window::destroy() noexcept {
    Impl* impl = impl_;
    if (!impl) return;
    impl_ = nullptr;
    impl->handler = nullptr;
    impl->hit_test = nullptr;
    impl->enter();
    impl->dead = true;
    x11::close_native(*impl, false);
    impl->leave();
}

bool Window::render() noexcept { return is_open() && impl_->draw(); }

void Window::invalidate() noexcept {
    if (is_open()) impl_->dirty = true;
}

void Window::set_clear_color(Color color) noexcept {
    if (!impl_) return;
    impl_->clear_color = color;
    invalidate();
}

void Window::set_ime_position(int x, int y) noexcept {
    if (!is_open() || !impl_->ic) return;
    impl_->spot = {static_cast<short>(x), static_cast<short>(y)};
    XVaNestedList list = XVaCreateNestedList(0, XNSpotLocation, &impl_->spot, nullptr);
    XSetICValues(impl_->ic, XNPreeditAttributes, list, nullptr);
    XFree(list);
}

bool Window::poll() noexcept {
    platform::poll();
    return is_open();
}

void Window::run() noexcept {
    while (is_open() && platform::wait(-1)) {
    }
}

bool Window::is_open() const noexcept { return impl_ && impl_->xid; }

float Window::scale() const noexcept { return is_open() ? x11::scale() : 1.0f; }

int Window::refresh_rate() const noexcept {
    x11::Connection* c = x11::connection();
    if (!is_open() || !c) return 0;
    // XRandR is optional, so it is loaded only if present.
    static void* library = dlopen("libXrandr.so.2", RTLD_NOW | RTLD_LOCAL);
    if (!library) return 0;
    using Get = void* (*)(Display*, ::Window);
    using Rate = short (*)(void*);
    using Release = void (*)(void*);
    const auto get = reinterpret_cast<Get>(dlsym(library, "XRRGetScreenInfo"));
    const auto rate = reinterpret_cast<Rate>(dlsym(library, "XRRConfigCurrentRate"));
    const auto release = reinterpret_cast<Release>(dlsym(library, "XRRFreeScreenConfigInfo"));
    if (!get || !rate || !release) return 0;
    void* info = get(c->dpy, c->root);
    if (!info) return 0;
    const int hz = rate(info);
    release(info);
    return hz;
}

void* Window::native_handle() const noexcept {
    return is_open() ? reinterpret_cast<void*>(static_cast<std::uintptr_t>(impl_->xid)) : nullptr;
}

Backend Window::backend() const noexcept {
    return impl_ && impl_->renderer ? impl_->renderer->backend() : Backend::Auto;
}

const char* Window::backend_name() const noexcept {
    return impl_ && impl_->renderer ? impl_->renderer->name() : "none";
}

} // namespace tgf
