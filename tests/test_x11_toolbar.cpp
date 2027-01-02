// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#include "check.hpp"
#include "globe/app.hpp"
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <sys/wait.h>
#include <unistd.h>
using namespace globe;
// The window named `title` among the root's children and their children (the sidebar panes are
// children of the one Globe window).
static Window find_in(Display* d, Window parent_window, const char* title, int depth) {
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
                found = find_in(d, children[i], title, depth - 1);
        }
        if (children)
            XFree(children);
    }
    return found;
}
Window find(Display* d, const char* title) {
    return find_in(d, DefaultRootWindow(d), title, 1);
}
int main(int argc, char** argv) {
    CHECK(argc == 2 || argc == 3);
    if (argc != 2 && argc != 3)
        return 1;
    int out[2];
    CHECK(pipe(out) == 0);
    const pid_t pid = fork();
    if (pid == 0) {
        close(out[0]);
        dup2(out[1], STDOUT_FILENO);
        close(out[1]);
        execl(argv[1], argv[1], "--size", "160x120", "--stats", static_cast<char*>(nullptr));
        _exit(127);
    }
    close(out[1]);
    auto* d = XOpenDisplay(nullptr);
    CHECK(d);
    if (!d)
        return 1;
    Window main = 0, toolbar = 0;
    for (int i = 0; i < 200 && (!main || !toolbar); ++i) {
        main = find(d, "Poodle Earth");
        toolbar = find(d, "Poodle Earth tools");
        usleep(10000);
    }
    CHECK(main && toolbar);
    auto motion = [&](int x, int y) {
        XEvent e{};
        e.xmotion.type = MotionNotify;
        e.xmotion.display = d;
        e.xmotion.window = main;
        e.xmotion.x = x;
        e.xmotion.y = y;
        XSendEvent(d, main, False, PointerMotionMask, &e);
        XFlush(d);
        usleep(20000);
    };
    auto click = [&](Command command) {
        const auto r = toolbar_button(command);
        XEvent e{};
        e.xbutton.type = ButtonPress;
        e.xbutton.display = d;
        e.xbutton.window = toolbar;
        e.xbutton.button = Button1;
        e.xbutton.x = r.x + 2;
        e.xbutton.y = r.y + 2;
        XSendEvent(d, toolbar, False, ButtonPressMask, &e);
        XFlush(d);
        usleep(20000);
    };
    const bool repaint_test = argc == 3;
    if (main && toolbar && repaint_test) {
        usleep(1000000); // let the initial one-shot refinement finish
        XMoveWindow(d, main, 20, 20);
        XFlush(d);
        for (int i = 0; i < 10; ++i) {
            XEvent expose{};
            expose.xexpose.type = Expose;
            expose.xexpose.display = d;
            expose.xexpose.window = main;
            XSendEvent(d, main, False, ExposureMask, &expose);
            XFlush(d);
            usleep(20000);
        }
        XEvent close{};
        close.xclient.type = ClientMessage;
        close.xclient.display = d;
        close.xclient.window = main;
        close.xclient.message_type = XInternAtom(d, "WM_PROTOCOLS", False);
        close.xclient.format = 32;
        close.xclient.data.l[0] = static_cast<long>(XInternAtom(d, "WM_DELETE_WINDOW", False));
        XSendEvent(d, main, False, NoEventMask, &close);
        XFlush(d);
    } else if (main && toolbar) {
        motion(80, 60);
        motion(0, 0);
        motion(80, 60);
        XEvent press{};
        press.xbutton.display = d;
        press.xbutton.window = main;
        press.xbutton.button = Button1;
        press.xbutton.x = 90;
        press.xbutton.y = 60;
        press.xbutton.type = ButtonPress;
        XSendEvent(d, main, False, ButtonPressMask, &press);
        press.xbutton.type = ButtonRelease;
        XSendEvent(d, main, False, ButtonReleaseMask, &press);
        XFlush(d);
        usleep(700000); // the card waits out the double-click window
        const auto info = find(d, "Poodle Earth information");
        CHECK(info);
        if (info) {
            XEvent wheel{};
            wheel.xbutton.display = d;
            wheel.xbutton.window = info;
            wheel.xbutton.type = ButtonPress;
            wheel.xbutton.button = Button5;
            XSendEvent(d, info, False, ButtonPressMask, &wheel);
            XFlush(d);
            usleep(20000);
        }
        {
            // P opens the looks palette; clicking the Relief row switches the look.
            XEvent key{};
            key.xkey.type = KeyPress;
            key.xkey.display = d;
            key.xkey.window = main;
            key.xkey.keycode = XKeysymToKeycode(d, XK_p);
            XSendEvent(d, main, False, KeyPressMask, &key);
            XFlush(d);
            usleep(300000);
            const auto looks = find(d, "Poodle Earth looks");
            CHECK(looks);
            if (looks) {
                XEvent press{};
                press.xbutton.type = ButtonPress;
                press.xbutton.display = d;
                press.xbutton.window = looks;
                press.xbutton.button = Button1;
                press.xbutton.x = 20;
                press.xbutton.y = 8 + 30 + 10; // second row
                XSendEvent(d, looks, False, ButtonPressMask, &press);
                XFlush(d);
                usleep(100000);
            }
        }
        {
            // M starts measuring; two clicks give the distance card (the first only marks a point).
            XEvent key{};
            key.xkey.type = KeyPress;
            key.xkey.display = d;
            key.xkey.window = main;
            key.xkey.keycode = XKeysymToKeycode(d, XK_m);
            XSendEvent(d, main, False, KeyPressMask, &key);
            XFlush(d);
            usleep(100000);
            for (const int x : {60, 100}) {
                XEvent press{};
                press.xbutton.display = d;
                press.xbutton.window = main;
                press.xbutton.button = Button1;
                press.xbutton.x = x;
                press.xbutton.y = 60;
                press.xbutton.type = ButtonPress;
                XSendEvent(d, main, False, ButtonPressMask, &press);
                press.xbutton.type = ButtonRelease;
                XSendEvent(d, main, False, ButtonReleaseMask, &press);
                XFlush(d);
                usleep(700000); // each click waits out the double-click window
            }
        }
        click(Command::AlignNorth); // disabled in initial north-up state
        click(Command::ToggleGraticule);
        click(Command::ToggleGraticule);
        // Preferences pane (a child of the Globe window): Imperial.
        {
            if (const auto prefs = find(d, "Poodle Earth preferences")) {
                for (const int y : {45}) {
                    XEvent click{};
                    click.xbutton.type = ButtonPress;
                    click.xbutton.display = d;
                    click.xbutton.window = prefs;
                    click.xbutton.button = Button1;
                    click.xbutton.x = 40;
                    click.xbutton.y = y;
                    XSendEvent(d, prefs, False, ButtonPressMask, &click);
                    XFlush(d);
                    usleep(60000);
                }
            } else
                CHECK(false);
        }
        {
            // Copy Information: Ctrl-C on the Globe window, then ask for the CLIPBOARD as text.
            XEvent key{};
            key.xkey.type = KeyPress;
            key.xkey.display = d;
            key.xkey.window = main;
            key.xkey.state = ControlMask;
            key.xkey.keycode = XKeysymToKeycode(d, XK_c);
            XSendEvent(d, main, False, KeyPressMask, &key);
            XFlush(d);
            usleep(150000);
            const Atom clipboard = XInternAtom(d, "CLIPBOARD", False);
            const Atom property = XInternAtom(d, "GLOBE_TEST_COPY", False);
            const Window me = XCreateSimpleWindow(d, DefaultRootWindow(d), 0, 0, 1, 1, 0, 0, 0);
            XSelectInput(d, me, PropertyChangeMask);
            XConvertSelection(d, clipboard, XA_STRING, property, me, CurrentTime);
            XFlush(d);
            std::string copied;
            for (int i = 0; i < 100; ++i) {
                XEvent ev;
                if (XCheckTypedWindowEvent(d, me, SelectionNotify, &ev)) {
                    if (ev.xselection.property != None) {
                        Atom type;
                        int format;
                        unsigned long count, after;
                        unsigned char* data = nullptr;
                        if (XGetWindowProperty(d, me, property, 0, 1024, True, AnyPropertyType,
                                               &type, &format, &count, &after, &data) == Success &&
                            data) {
                            copied.assign(reinterpret_cast<char*>(data), count);
                            XFree(data);
                        }
                    }
                    break;
                }
                usleep(20000);
            }
            CHECK(copied.rfind("Distance\n", 0) == 0 || copied.rfind("Distancia\n", 0) == 0);
            XDestroyWindow(d, me);
        }
        click(Command::Quit);
    } else {
        kill(pid, SIGTERM);
    }
    XCloseDisplay(d);
    std::string text;
    char buf[1024];
    ssize_t n;
    while ((n = read(out[0], buf, sizeof(buf))) > 0)
        text.append(buf, static_cast<std::size_t>(n));
    close(out[0]);
    int status = 0;
    waitpid(pid, &status, 0);
    CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
    if (repaint_test) {
        CHECK(text.find("\"frames\": 1,") != std::string::npos);
        // The line layer alone, one composited frame per ring pass and for the limb pass, the end.
        const auto bands = kRefinePasses + 3;
        CHECK(text.find("\"refine_bands\": " + std::to_string(bands) + ",") != std::string::npos);
    } else {
        CHECK(text.find("\"toolbar_commands\": 3") != std::string::npos);
        // Nine before the pointing hand: it adds the changes into and out of a clickable state
        // (a selected country, a place under the pointer, measuring).
        // The first press is near a city too small for a dot at this zoom (#38), so no hand there.
        CHECK(text.find("\"cursor_changes\": 10") != std::string::npos);
        CHECK(text.find("\"info_cards\": 2") != std::string::npos); // country card, then distance
        CHECK(text.find("\"info_scrolls\": 1") != std::string::npos);
        CHECK(text.find("\"units\": 1,") != std::string::npos);        // Imperial
        CHECK(text.find("\"terrain_style\": 1") != std::string::npos); // Relief, via the palette
    }
    if (test::failures())
        std::fprintf(stderr, "%s\n", text.c_str());
    return TEST_MAIN_RESULT();
}
