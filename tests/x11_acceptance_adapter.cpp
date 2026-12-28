// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// Small process-isolated adapter: discovery/readback follows test_x11_country_names.
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <cstdio>
#include <cstring>

namespace {
Window find(Display* d, Window parent, int depth) {
    Window root = 0, ancestor = 0, *children = nullptr, found = 0;
    unsigned count = 0;
    if (!XQueryTree(d, parent, &root, &ancestor, &children, &count))
        return 0;
    for (unsigned i = 0; i < count && !found; ++i) {
        char* name = nullptr;
        if (XFetchName(d, children[i], &name) && name) {
            if (std::strcmp(name, "Poodle Earth") == 0)
                found = children[i];
            XFree(name);
        }
        if (!found && depth > 0)
            found = find(d, children[i], depth - 1);
    }
    if (children)
        XFree(children);
    return found;
}
unsigned char channel(unsigned long pixel, unsigned long mask) {
    if (!mask)
        return 0;
    while (!(mask & 1UL)) {
        pixel >>= 1;
        mask >>= 1;
    }
    return static_cast<unsigned char>(((pixel & mask) * 255UL) / mask);
}
} // namespace
int main(int argc, char** argv) {
    if (argc != 2)
        return 2;
    auto* d = XOpenDisplay(nullptr);
    if (!d)
        return 2;
    const Window w = find(d, DefaultRootWindow(d), 1);
    if (!w) {
        XCloseDisplay(d);
        return 3; // Not discovered yet; host owns the deadline.
    }
    XWindowAttributes attributes{};
    if (!XGetWindowAttributes(d, w, &attributes) || attributes.map_state != IsViewable) {
        XCloseDisplay(d);
        return 3;
    }
    int result = 0;
    if (std::strcmp(argv[1], "capture") == 0) {
        Window root = 0;
        int x = 0, y = 0;
        unsigned width = 0, height = 0, border = 0, depth = 0;
        if (!XGetGeometry(d, w, &root, &x, &y, &width, &height, &border, &depth) || width > 1200 ||
            height > 800) {
            result = 2;
        } else {
            auto* image = XGetImage(d, w, 0, 0, width, height, AllPlanes, ZPixmap);
            if (!image) {
                result = 2;
            } else {
                std::printf("P6\n%u %u\n255\n", width, height);
                for (unsigned row = 0; row < height; ++row) {
                    for (unsigned col = 0; col < width; ++col) {
                        const auto p =
                            XGetPixel(image, static_cast<int>(col), static_cast<int>(row));
                        const unsigned char rgb[] = {channel(p, image->red_mask),
                                                     channel(p, image->green_mask),
                                                     channel(p, image->blue_mask)};
                        if (std::fwrite(rgb, 1, 3, stdout) != 3)
                            result = 2;
                    }
                }
                XDestroyImage(image);
            }
        }
    } else if (std::strcmp(argv[1], "b") == 0 || std::strcmp(argv[1], "quit") == 0) {
        const bool quit = std::strcmp(argv[1], "quit") == 0; // Control-Q
        XEvent e{};
        e.xkey.type = KeyPress;
        e.xkey.display = d;
        e.xkey.window = w;
        e.xkey.root = DefaultRootWindow(d);
        e.xkey.same_screen = True;
        e.xkey.keycode = XKeysymToKeycode(d, quit ? XK_q : XK_b);
        e.xkey.state = quit ? ControlMask : 0;
        if (!e.xkey.keycode || !XSendEvent(d, w, False, KeyPressMask, &e))
            result = 2;
        XSync(d, False);
    } else {
        result = 2;
    }
    XCloseDisplay(d);
    return result;
}
