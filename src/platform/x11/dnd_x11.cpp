// Receiving files and text dragged from other applications (XDND protocol).
#include "platform/x11/x11_common.h"

#include <algorithm>
#include <cstdlib>
#include <vector>

namespace tgf::x11 {
namespace {

struct Drag {
    ::Window source = 0, target = 0;
    Atom type = 0;
    int x = 0, y = 0;
} g_drag;

void reply(Connection& c, Atom message, bool accepted) noexcept {
    XEvent m{};
    m.xclient.type = ClientMessage;
    m.xclient.window = g_drag.source;
    m.xclient.message_type = message;
    m.xclient.format = 32;
    m.xclient.data.l[0] = static_cast<long>(g_drag.target);
    m.xclient.data.l[1] = accepted ? 1 : 0;
    const long action = accepted ? static_cast<long>(c.atoms.xdnd_copy) : 0;
    m.xclient.data.l[message == c.atoms.xdnd_status ? 4 : 2] = action;
    XSendEvent(c.dpy, g_drag.source, False, 0, &m);
}

void enter(Connection& c, const XClientMessageEvent& e) noexcept {
    g_drag = {static_cast<::Window>(e.data.l[0]), e.window, 0, 0, 0};
    std::vector<Atom> offered;
    if (e.data.l[1] & 1) { // more than three types: they are in a property
        Atom type = 0;
        int format = 0;
        unsigned long count = 0, left = 0;
        unsigned char* data = nullptr;
        if (XGetWindowProperty(c.dpy, g_drag.source, c.atoms.xdnd_type_list, 0, 1024, False,
                               XA_ATOM, &type, &format, &count, &left, &data) == Success &&
            data) {
            const auto* atoms = reinterpret_cast<const Atom*>(data);
            offered.assign(atoms, atoms + count);
            XFree(data);
        }
    } else {
        for (int i = 2; i < 5; ++i) offered.push_back(static_cast<Atom>(e.data.l[i]));
    }
    for (const Atom wanted :
         {c.atoms.uri_list, c.atoms.utf8, c.atoms.text_utf8, c.atoms.text_plain}) {
        if (std::find(offered.begin(), offered.end(), wanted) != offered.end()) {
            g_drag.type = wanted;
            break;
        }
    }
}

int hex(char c) noexcept {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// "file://host/a%20b\r\n" -> "/a b"
void deliver_files(const std::string& list) noexcept {
    std::size_t start = 0;
    while (start < list.size()) {
        std::size_t end = list.find('\n', start);
        if (end == std::string::npos) end = list.size();
        std::string line = list.substr(start, end - start);
        start = end + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == '\0')) line.pop_back();
        if (line.rfind("file://", 0) != 0) continue;
        const std::size_t slash = line.find('/', 7);
        if (slash == std::string::npos) continue;
        std::string path;
        for (std::size_t i = slash; i < line.size(); ++i) {
            if (line[i] == '%' && i + 2 < line.size() && hex(line[i + 1]) >= 0 &&
                hex(line[i + 2]) >= 0) {
                path += static_cast<char>(hex(line[i + 1]) * 16 + hex(line[i + 2]));
                i += 2;
            } else {
                path += line[i];
            }
        }
        drop(g_drag.target, EventType::DropFile, path.c_str(), g_drag.x, g_drag.y);
    }
}

} // namespace

bool dnd_event(XEvent& e) noexcept {
    Connection* c = connection();
    if (!c) return false;
    if (e.type == SelectionNotify && e.xselection.selection == c->atoms.xdnd_selection) {
        std::string data;
        const bool ok = e.xselection.property &&
                        read_property(e.xselection.requestor, e.xselection.property, data);
        if (ok && g_drag.type == c->atoms.uri_list) deliver_files(data);
        else if (ok) drop(g_drag.target, EventType::DropText, data.c_str(), g_drag.x, g_drag.y);
        reply(*c, c->atoms.xdnd_finished, ok);
        g_drag = {};
        return true;
    }
    if (e.type != ClientMessage) return false;
    const XClientMessageEvent& m = e.xclient;
    if (m.message_type == c->atoms.xdnd_enter) {
        enter(*c, m);
    } else if (m.message_type == c->atoms.xdnd_position) {
        g_drag.source = static_cast<::Window>(m.data.l[0]);
        g_drag.target = m.window;
        const int root_x = static_cast<int>(m.data.l[2] >> 16),
                  root_y = static_cast<int>(m.data.l[2] & 0xFFFF);
        ::Window child = 0;
        XTranslateCoordinates(c->dpy, c->root, m.window, root_x, root_y, &g_drag.x, &g_drag.y,
                              &child);
        reply(*c, c->atoms.xdnd_status, g_drag.type && accepts_input(m.window));
    } else if (m.message_type == c->atoms.xdnd_drop) {
        if (g_drag.type && accepts_input(m.window)) {
            XConvertSelection(c->dpy, c->atoms.xdnd_selection, g_drag.type, c->atoms.transfer,
                              m.window, static_cast<Time>(m.data.l[2]));
        } else {
            reply(*c, c->atoms.xdnd_finished, false);
            g_drag = {};
        }
    } else if (m.message_type == c->atoms.xdnd_leave) {
        g_drag = {};
    } else {
        return false;
    }
    return true;
}

} // namespace tgf::x11
