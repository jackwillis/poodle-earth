// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// Hover names under Xvfb (#220): a stationary pointer on a city dot whose name is not drawn gets a
// tooltip drawn on the window; a drawn name does not; leaving, a key, a view change, focus loss and
// the City Names toggle clear or change it. Synthetic events only, so no window manager or input
// extension is needed. The tooltip is read as window pixels and, at exit, in the --stats JSON.
#include "check.hpp"
#include "globe/app.hpp"
#include "globe/places.hpp"
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>
using namespace globe;

namespace {
constexpr int kW = 480, kH = 360;
Display* d = nullptr;
Window globe_window = 0, tools_window = 0;

Window find_in(Window parent_window, const char* title, int depth) {
    Window root, parent, *children = nullptr;
    unsigned count = 0;
    Window found = 0;
    if (XQueryTree(d, parent_window, &root, &parent, &children, &count)) {
        for (unsigned i = 0; i < count && !found; ++i) {
            char* name = nullptr;
            if (XFetchName(d, children[i], &name) && name) {
                if (std::strcmp(name, title) == 0)
                    found = children[i];
                XFree(name);
            }
            if (!found && depth > 0)
                found = find_in(children[i], title, depth - 1);
        }
        if (children)
            XFree(children);
    }
    return found;
}
std::uint64_t pixels() {
    XSync(d, False);
    auto* image = XGetImage(d, globe_window, 0, 0, kW, kH, AllPlanes, ZPixmap);
    CHECK(image);
    if (!image)
        return 0;
    std::uint64_t hash = 1469598103934665603ULL;
    for (int y = 0; y < kH; ++y)
        for (int x = 0; x < kW; ++x)
            hash = (hash ^ XGetPixel(image, x, y)) * 1099511628211ULL;
    XDestroyImage(image);
    return hash;
}
void send(Window w, XEvent& e, long mask, int wait_us = 0) {
    XSendEvent(d, w, False, mask, &e);
    XFlush(d);
    if (wait_us)
        usleep(wait_us);
}
void motion(int x, int y, int wait_us) {
    XEvent e{};
    e.xmotion.type = MotionNotify;
    e.xmotion.display = d;
    e.xmotion.window = globe_window;
    e.xmotion.x = x;
    e.xmotion.y = y;
    send(globe_window, e, PointerMotionMask, wait_us);
}
void leave(int wait_us) {
    XEvent e{};
    e.xcrossing.type = LeaveNotify;
    e.xcrossing.display = d;
    e.xcrossing.window = globe_window;
    send(globe_window, e, LeaveWindowMask, wait_us);
}
void focus(bool in, int wait_us) {
    XEvent e{};
    e.xfocus.type = in ? FocusIn : FocusOut;
    e.xfocus.display = d;
    e.xfocus.window = globe_window;
    e.xfocus.mode = NotifyNormal;
    e.xfocus.detail = NotifyNonlinear;
    send(globe_window, e, FocusChangeMask, wait_us);
}
void button(unsigned which, bool press, int x, int y, int wait_us) {
    XEvent e{};
    e.xbutton.type = press ? ButtonPress : ButtonRelease;
    e.xbutton.display = d;
    e.xbutton.window = globe_window;
    e.xbutton.button = which;
    e.xbutton.x = x;
    e.xbutton.y = y;
    send(globe_window, e, press ? ButtonPressMask : ButtonReleaseMask, wait_us);
}
void toggle_city_names() {
    XEvent e{};
    e.xbutton.type = ButtonPress;
    e.xbutton.display = d;
    e.xbutton.window = tools_window;
    e.xbutton.button = Button1;
    e.xbutton.x = 20;
    e.xbutton.y = kToolbarHeight + 38;
    send(tools_window, e, ButtonPressMask, 200000);
}
long stat(const std::string& json, const char* key) {
    const auto at = json.find(std::string("\"") + key + "\": ");
    if (at == std::string::npos)
        return -1;
    const char* begin = json.c_str() + at + std::strlen(key) + 4;
    char* end = nullptr;
    errno = 0;
    const long value = std::strtol(begin, &end, 10);
    return errno || end == begin ? -1 : value;
}

struct Dot {
    std::uint32_t id;
    int x, y;
    std::uint8_t tier;
};
constexpr int kDwellWait = 800000; // dwell is 500 ms; leave room for a loaded machine
} // namespace

int main(int argc, char** argv) {
    if (argc != 3)
        return 2;
    // The dots the window shows, from the same pack the binary embeds.
    std::ifstream file(std::string(argv[2]) + "/data/cities.gplc", std::ios::binary);
    const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(file)), {});
    const auto places = Places::parse(bytes.data(), bytes.size());
    CHECK(places);
    if (!places)
        return 1;
    const auto camera = initial_model(kW, kH).camera;
    CHECK(max_place_tier(camera) == 0); // the whole globe names only the largest cities
    std::vector<Dot> all;
    for (std::uint32_t i = 0; i < places->count(); ++i) {
        const auto v = to_camera_space(camera, to_unit_vector(places->point(i)));
        if (v.z < 0)
            continue;
        const auto p = to_screen(camera, v);
        const int x = static_cast<int>(std::lround(p.x)), y = static_cast<int>(std::lround(p.y));
        if (x >= 4 && x < kW - 4 && y >= 4 && y < kH - 4)
            all.push_back({i, x, y, places->tier(i)});
    }
    // Dots no other dot shares a pixel neighbourhood with, so the pointer at a dot picks that one.
    std::vector<Dot> alone;
    for (const auto& a : all) {
        bool clear = true;
        for (const auto& b : all)
            if (a.id != b.id && std::abs(a.x - b.x) < 3 && std::abs(a.y - b.y) < 3)
                clear = false;
        if (clear)
            alone.push_back(a);
    }
    std::printf("visible dots %zu, isolated %zu, radius %.1f\n", all.size(), alone.size(),
                camera.radius_px);
    std::vector<Dot> small, large;
    for (const auto& a : alone)
        (a.tier == 0 ? large : small).push_back(a);
    CHECK(!small.empty() && !large.empty());
    if (small.empty() || large.empty())
        return 1;

    int out_pipe[2];
    if (pipe(out_pipe))
        return 3;
    const auto pid = fork();
    if (!pid) {
        dup2(out_pipe[1], 1);
        close(out_pipe[0]);
        execl(argv[1], argv[1], "--size", "480x360", "--stats", static_cast<char*>(nullptr));
        _exit(127);
    }
    close(out_pipe[1]);
    d = XOpenDisplay(nullptr);
    if (!d)
        return 3;
    for (int i = 0; i < 200 && (!globe_window || !tools_window); ++i) {
        globe_window = find_in(DefaultRootWindow(d), "Poodle Earth", 1);
        tools_window = find_in(DefaultRootWindow(d), "Poodle Earth tools", 1);
        usleep(10000);
    }
    CHECK(globe_window && tools_window);
    if (!globe_window || !tools_window)
        return 4;
    XMoveWindow(d, globe_window, 0, 0);
    XMoveWindow(d, tools_window, kW + 10, 0); // clear of the globe, whose covered pixels read wrong
    XMapRaised(d, tools_window);
    XFlush(d);
    usleep(2500000); // first frame and refinement settle; labels drawn
    leave(300000);
    const auto named = pixels();

    // 0. A city too small for this zoom has no dot (#38), so resting on its place names nothing.
    //    A dot of a larger city in reach of the pointer would still answer, so take others.
    int rested = 0;
    for (const auto& dot : small) {
        const bool apart = std::none_of(all.begin(), all.end(), [&](const Dot& other) {
            return other.tier == 0 && std::hypot(other.x - dot.x, other.y - dot.y) <= 8;
        });
        if (!apart || rested == 3)
            continue;
        ++rested;
        motion(dot.x, dot.y, kDwellWait);
        CHECK(pixels() == named);
        leave(200000);
    }
    CHECK(rested == 3);

    // 1. A dot without its name on the map gets a tooltip after the dwell, not before, and leaving
    //    puts the window back exactly as it was. City Names is off here, so no dot has its name.
    toggle_city_names();
    leave(100000);
    auto bare = pixels();
    CHECK(bare != named);
    const Dot first = large.front();
    motion(first.x, first.y, 150000);
    CHECK(pixels() == bare); // 150 ms: still waiting
    usleep(kDwellWait);
    const auto with_tip = pixels();
    CHECK(with_tip != bare);
    leave(200000);
    CHECK(pixels() == bare);

    // 2. A pointer that wanders a pixel or two keeps its dwell; one that moves restarts it.
    motion(first.x, first.y, 300000);
    motion(first.x + 1, first.y + 1, 400000);
    CHECK(pixels() == with_tip); // identical bubble: it follows the dwell's first point
    motion(first.x + 2, first.y + 1, 0);
    leave(200000);

    toggle_city_names();
    CHECK(pixels() == named);
    const auto unnamed = bare;
    bare = named;

    // 3. Each isolated big city: its name is either on the map (no tooltip) or was dropped by the
    //    placer (tooltip). Both must occur on a crowded enough window; whichever happens agrees
    //    with the stats at exit.
    int drawn_names = 0, dropped_names = 0;
    Dot labelled{};
    for (const auto& dot : large) {
        motion(dot.x, dot.y, kDwellWait);
        const bool tip = pixels() != bare;
        std::printf("  %s at %d,%d: %s\n", std::string(places->name(dot.id)).c_str(), dot.x, dot.y,
                    tip ? "tooltip" : "name drawn");
        leave(200000);
        CHECK(pixels() == bare);
        if (tip) {
            ++dropped_names;
        } else {
            ++drawn_names;
            labelled = dot;
        }
    }
    std::printf("large dots: %d with a drawn name, %d tooltips\n", drawn_names, dropped_names);
    CHECK(drawn_names > 0);
    if (drawn_names == 0)
        return 1;

    // 4. The City Names toggle: with its name gone from the map the large city is named by a
    //    tooltip; with it back, not.
    toggle_city_names();
    const auto no_names = pixels();
    CHECK(no_names == unnamed);
    leave(100000);
    motion(labelled.x, labelled.y, kDwellWait);
    CHECK(pixels() != no_names);
    toggle_city_names(); // repaints with names; the tooltip goes with the old frame
    CHECK(pixels() == bare);
    usleep(kDwellWait);
    CHECK(pixels() == bare); // pointer still there, its name is drawn again: nothing to add
    leave(200000);

    // 5. Clearing: a key, losing focus, a click and a view change each take the tooltip away.
    toggle_city_names();
    leave(100000);
    bare = pixels();
    CHECK(bare == unnamed);
    auto shown = [&] {
        motion(first.x, first.y, kDwellWait);
        CHECK(pixels() == with_tip);
    };
    shown();
    XEvent key{};
    key.xkey.type = KeyPress;
    key.xkey.display = d;
    key.xkey.window = globe_window;
    key.xkey.keycode = XKeysymToKeycode(d, XK_Shift_L);
    send(globe_window, key, KeyPressMask, 200000);
    CHECK(pixels() == bare);
    usleep(kDwellWait);
    CHECK(pixels() == bare); // dismissed until the pointer moves
    leave(100000);
    shown();
    focus(false, 200000);
    CHECK(pixels() == bare);
    focus(true, 100000);
    leave(100000);
    shown();
    // The click opens the card as it always did; the tooltip is gone and does not return at once.
    button(Button1, true, first.x, first.y, 50000);
    button(Button1, false, first.x, first.y, 700000);
    CHECK(pixels() != with_tip);
    leave(200000);
    usleep(1500000);
    leave(300000);
    // The clicked city keeps its pointer (#394), so the view is no longer the bare one.
    const auto before_zoom = pixels();
    CHECK(before_zoom != bare);
    motion(first.x, first.y, kDwellWait);
    CHECK(pixels() != before_zoom); // the tooltip, over the pointed-at view
    button(Button4, true, first.x, first.y, 20000);
    button(Button4, false, first.x, first.y, 100000);
    CHECK(pixels() != with_tip); // zoomed: the bubble belongs to a view that is gone
    CHECK(pixels() != before_zoom);

    XEvent close{};
    close.xclient.type = ClientMessage;
    close.xclient.display = d;
    close.xclient.window = globe_window;
    close.xclient.message_type = XInternAtom(d, "WM_PROTOCOLS", False);
    close.xclient.format = 32;
    close.xclient.data.l[0] = static_cast<long>(XInternAtom(d, "WM_DELETE_WINDOW", False));
    send(globe_window, close, NoEventMask);
    std::string json;
    char buf[4096];
    for (ssize_t n; (n = read(out_pipe[0], buf, sizeof buf)) > 0;)
        json.append(buf, static_cast<std::size_t>(n));
    int status = 0;
    waitpid(pid, &status, 0);
    CHECK(status == 0);
    XCloseDisplay(d);

    // The binary's own account agrees with what the pixels showed.
    CHECK(stat(json, "tooltips_shown") >= 1 + dropped_names + 1);
    CHECK(stat(json, "tooltips_suppressed") >= drawn_names);
    CHECK(stat(json, "tooltip_clears") >= 1);
    CHECK(stat(json, "info_cards") >= 1);
    CHECK(json.find(std::string("\"") + std::string(places->name(first.id)) + "\"") !=
          std::string::npos);
    std::printf("tooltips shown %ld, suppressed %ld, cleared %ld\n", stat(json, "tooltips_shown"),
                stat(json, "tooltips_suppressed"), stat(json, "tooltip_clears"));
    std::printf("hover name Xvfb test: %d failures\n", test::failures());
    return test::failures() ? 1 : 0;
}
