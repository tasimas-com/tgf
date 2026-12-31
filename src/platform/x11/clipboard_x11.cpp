// The X11 clipboard: the owning program hands out the data when asked, so it
// must keep running its event loop.
#include "platform/x11/x11_common.h"

#include <poll.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <vector>

namespace tgf {
namespace x11 {
namespace {

struct Item {
    Atom type;
    std::string data;
};
struct Transfer { // a large value sent in pieces
    ::Window requestor;
    Atom property, type;
    std::string data;
    std::size_t sent = 0;
};

std::vector<Item> g_items; // what this program put on the clipboard
std::vector<Transfer> g_transfers;

std::size_t chunk_size(Display* dpy) noexcept {
    return std::min<std::size_t>(static_cast<std::size_t>(XMaxRequestSize(dpy)) * 2, 1 << 18);
}

bool wait_event(Connection& c, ::Window window, int type, XEvent& event) noexcept {
    using Clock = std::chrono::steady_clock;
    const auto deadline = Clock::now() + std::chrono::seconds(1);
    while (!XCheckTypedWindowEvent(c.dpy, window, type, &event)) {
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline -
                                                                                Clock::now());
        if (left.count() <= 0) return false;
        XFlush(c.dpy);
        pollfd fd{ConnectionNumber(c.dpy), POLLIN, 0};
        ::poll(&fd, 1, static_cast<int>(std::min<long long>(left.count(), 20)));
    }
    return true;
}

bool take(Connection& c, ::Window window, Atom property, Atom& type, std::string& out) noexcept {
    int format = 0;
    unsigned long count = 0, left = 0;
    unsigned char* data = nullptr;
    if (XGetWindowProperty(c.dpy, window, property, 0, 0x1FFFFFFF, True, AnyPropertyType, &type,
                           &format, &count, &left, &data) != Success)
        return false;
    const std::size_t unit = format == 32 ? sizeof(long) : static_cast<std::size_t>(format / 8);
    if (data) {
        out.append(reinterpret_cast<const char*>(data), count * unit);
        XFree(data);
    }
    return true;
}

void answer(Connection& c, const XSelectionRequestEvent& request) noexcept {
    XEvent reply{};
    reply.xselection.type = SelectionNotify;
    reply.xselection.requestor = request.requestor;
    reply.xselection.selection = request.selection;
    reply.xselection.target = request.target;
    reply.xselection.time = request.time;
    const Atom property = request.property ? request.property : request.target;
    if (request.target == c.atoms.targets) {
        std::vector<Atom> targets{c.atoms.targets};
        for (const Item& item : g_items) targets.push_back(item.type);
        XChangeProperty(c.dpy, request.requestor, property, XA_ATOM, 32, PropModeReplace,
                        reinterpret_cast<const unsigned char*>(targets.data()),
                        static_cast<int>(targets.size()));
        reply.xselection.property = property;
    } else {
        for (const Item& item : g_items) {
            if (item.type != request.target) continue;
            if (item.data.size() > chunk_size(c.dpy)) {
                const long size = static_cast<long>(item.data.size());
                XSelectInput(c.dpy, request.requestor, PropertyChangeMask);
                XChangeProperty(c.dpy, request.requestor, property, c.atoms.incr, 32,
                                PropModeReplace, reinterpret_cast<const unsigned char*>(&size), 1);
                g_transfers.push_back({request.requestor, property, item.type, item.data, 0});
            } else {
                XChangeProperty(c.dpy, request.requestor, property, item.type, 8, PropModeReplace,
                                reinterpret_cast<const unsigned char*>(item.data.data()),
                                static_cast<int>(item.data.size()));
            }
            reply.xselection.property = property;
            break;
        }
    }
    XSendEvent(c.dpy, request.requestor, False, 0, &reply);
}

bool own(Connection& c, std::vector<Item> items) noexcept {
    g_items = std::move(items);
    XSetSelectionOwner(c.dpy, c.atoms.clipboard, c.helper, CurrentTime);
    if (XGetSelectionOwner(c.dpy, c.atoms.clipboard) == c.helper) return true;
    g_items.clear();
    TGF_REPORT(ClipboardUnavailable, "another program kept the clipboard");
    return false;
}

std::size_t read(Atom type, void* out, std::size_t capacity, bool text) noexcept {
    Connection* c = connection();
    if (!c) return 0;
    std::string data;
    const ::Window owner = XGetSelectionOwner(c->dpy, c->atoms.clipboard);
    if (!owner) return 0;
    if (owner == c->helper) {
        const auto item = std::find_if(g_items.begin(), g_items.end(),
                                       [type](const Item& i) { return i.type == type; });
        if (item == g_items.end()) return 0;
        data = item->data;
    } else {
        XConvertSelection(c->dpy, c->atoms.clipboard, type, c->atoms.transfer, c->helper,
                          CurrentTime);
        XEvent event;
        if (!wait_event(*c, c->helper, SelectionNotify, event)) {
            TGF_REPORT(ClipboardUnavailable, "the program holding the data did not answer");
            return 0;
        }
        if (!event.xselection.property) return 0; // not offered in this format
        if (!read_property(c->helper, c->atoms.transfer, data)) return 0;
    }
    if (text) data += '\0';
    if (out && capacity && !data.empty())
        std::memcpy(out, data.data(), std::min(capacity, data.size()));
    return data.size();
}

} // namespace

bool read_property(::Window window, Atom property, std::string& out) noexcept {
    Connection* c = connection();
    if (!c) return false;
    Atom type = 0;
    // Discard notifications from before this value was written.
    XEvent stale;
    while (XCheckTypedWindowEvent(c->dpy, window, PropertyNotify, &stale)) {
    }
    if (!take(*c, window, property, type, out)) return false;
    if (type != c->atoms.incr) return true;
    out.clear(); // deleting the property asked for the first piece
    for (;;) {
        XEvent event;
        if (!wait_event(*c, window, PropertyNotify, event)) {
            TGF_REPORT(ClipboardUnavailable, "a large transfer stopped half way");
            return false;
        }
        if (event.xproperty.atom != property || event.xproperty.state != PropertyNewValue)
            continue;
        const std::size_t before = out.size();
        if (!take(*c, window, property, type, out)) return false;
        if (out.size() == before) return true; // an empty piece ends the transfer
    }
}

bool clipboard_event(XEvent& e) noexcept {
    Connection* c = connection();
    if (!c) return false;
    if (e.type == SelectionRequest) {
        if (e.xselectionrequest.selection == c->atoms.clipboard) answer(*c, e.xselectionrequest);
        return true;
    }
    if (e.type == SelectionClear) { // another program copied something
        if (e.xselectionclear.selection == c->atoms.clipboard) g_items.clear();
        return true;
    }
    if (e.type == PropertyNotify && e.xproperty.state == PropertyDelete) {
        for (auto it = g_transfers.begin(); it != g_transfers.end(); ++it) {
            if (it->requestor != e.xproperty.window || it->property != e.xproperty.atom) continue;
            const std::size_t size = std::min(chunk_size(c->dpy), it->data.size() - it->sent);
            XChangeProperty(c->dpy, it->requestor, it->property, it->type, 8, PropModeReplace,
                            reinterpret_cast<const unsigned char*>(it->data.data() + it->sent),
                            static_cast<int>(size));
            it->sent += size;
            if (!size) g_transfers.erase(it);
            return true;
        }
    }
    return false;
}

} // namespace x11

namespace platform {

bool set_clipboard_text(const char* utf8) noexcept {
    x11::Connection* c = x11::connection();
    if (!utf8 || !c) return false;
    return x11::own(*c, {{c->atoms.utf8, utf8},
                         {c->atoms.text_utf8, utf8},
                         {c->atoms.text_plain, utf8}});
}

std::size_t get_clipboard_text(char* out, std::size_t capacity) noexcept {
    x11::Connection* c = x11::connection();
    return c ? x11::read(c->atoms.utf8, out, capacity, true) : 0;
}

bool set_clipboard_data(const char* format, const void* data, std::size_t size) noexcept {
    x11::Connection* c = x11::connection();
    if (!format || !*format || !data || !size || !c) return false;
    return x11::own(*c, {{XInternAtom(c->dpy, format, False),
                          std::string(static_cast<const char*>(data), size)}});
}

std::size_t get_clipboard_data(const char* format, void* out, std::size_t capacity) noexcept {
    x11::Connection* c = x11::connection();
    if (!format || !*format || !c) return 0;
    return x11::read(XInternAtom(c->dpy, format, False), out, capacity, false);
}

} // namespace platform
} // namespace tgf
