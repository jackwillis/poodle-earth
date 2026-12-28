# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""Drive the unmodified X11 program with real key presses and check what they do.

Run by hand; CTest does not run it. test_x11_keys covers the same rules with sent events. This
adds what sent events cannot show: the server and a window manager decide which window has the
keyboard, and Shift, Ctrl, Alt and the keyboard layout are the server's own. It needs the XTEST
library (libXtst), and `setxkbmap` for the layout checks.

  python3 tests/xvfb_run.py --screen 1100x900x24 -- \\
    python3 tests/x11_live_keys.py build/poodle-earth [--wm openbox] [--layouts us,de,fr,ru]

CONTROL lines show that keys arrive and captures can tell a difference. If one fails, the run
proves nothing. Exits 0 if everything passed, 1 if a check failed, 2 if a control failed or the
setup did.
"""
import argparse
import ctypes as C
import shutil
import subprocess
import sys
import time

P, UL, I, U = C.c_void_p, C.c_ulong, C.c_int, C.c_uint


class Image(C.Structure):
    _fields_ = [("width", I), ("height", I), ("xoffset", I), ("format", I), ("data", P),
                ("byte_order", I), ("bitmap_unit", I), ("bitmap_bit_order", I), ("bitmap_pad", I),
                ("depth", I), ("bytes_per_line", I)]


def library(name, functions):
    lib = C.CDLL(name)
    for function, (result, *arguments) in functions.items():
        getattr(lib, function).restype = result
        getattr(lib, function).argtypes = arguments
    return lib


X = library("libX11.so.6", {
    "XOpenDisplay": (P, C.c_char_p), "XDefaultRootWindow": (UL, P), "XSync": (I, P, I),
    "XStringToKeysym": (UL, C.c_char_p), "XKeysymToKeycode": (C.c_ubyte, P, UL),
    "XQueryTree": (I, P, UL, P, P, P, P), "XFetchName": (I, P, UL, P), "XFree": (I, P),
    "XGetInputFocus": (I, P, P, P), "XGetGeometry": (I, P, UL, P, P, P, P, P, P, P),
    "XGetImage": (C.POINTER(Image), P, UL, I, I, U, U, UL, I),
    "XTranslateCoordinates": (I, P, UL, UL, I, I, P, P, P),
})
T = library("libXtst.so.6", {
    "XTestFakeKeyEvent": (I, P, U, I, UL), "XTestFakeButtonEvent": (I, P, U, I, UL),
    "XTestFakeMotionEvent": (I, P, I, I, I, UL),
})
ERRORS = C.CFUNCTYPE(I, P, P)(lambda _display, _event: 0)  # a window may close while it is listed
X.XSetErrorHandler(ERRORS)

GLOBE, FIND = "Poodle Earth", "Poodle Earth find"
failed = {"CONTROL": 0, "CHECK": 0}


def report(kind, what, ok):
    failed[kind] += not ok
    print(f"{'pass' if ok else 'FAIL'}  {kind:8}{what}", flush=True)


class Session:
    def __init__(self, program):
        self.display = X.XOpenDisplay(None)
        if not self.display:
            raise SystemExit("no display")
        self.root = X.XDefaultRootWindow(self.display)
        self.program = subprocess.Popen([program, "--size", "640x480"], stdout=subprocess.DEVNULL)
        if not self.until(lambda: self.window(GLOBE)):
            self.end()
            print("the globe window never appeared", file=sys.stderr)
            raise SystemExit(2)
        self.settled()
        self.click_globe_corner()

    @staticmethod
    def until(condition, seconds=10):
        deadline = time.monotonic() + seconds
        while time.monotonic() < deadline:
            if condition():
                return True
            time.sleep(0.05)
        return False

    def windows(self, parent=None, depth=3):
        root, up, children, count = UL(), UL(), C.POINTER(UL)(), U()
        if not X.XQueryTree(self.display, parent or self.root, C.byref(root), C.byref(up),
                            C.byref(children), C.byref(count)):
            return
        ids = [children[i] for i in range(count.value)]
        if count.value:
            X.XFree(children)
        for window in ids:
            name = C.c_char_p()
            X.XFetchName(self.display, window, C.byref(name))
            yield window, (name.value or b"").decode(errors="replace")
            if depth:
                yield from self.windows(window, depth - 1)

    def window(self, name):
        return next((w for w, title in self.windows() if title == name), None)

    def focus(self):
        window, revert = UL(), I()
        X.XGetInputFocus(self.display, C.byref(window), C.byref(revert))
        return window.value

    def click_globe_corner(self):
        # Off the globe, so it selects nothing; it gives the window the keyboard under a manager
        # that focuses on a click, and keeps the pointer inside for a server without one.
        x, y, child = I(), I(), UL()
        X.XTranslateCoordinates(self.display, self.window(GLOBE), self.root, 4, 4, C.byref(x),
                                C.byref(y), C.byref(child))
        T.XTestFakeMotionEvent(self.display, -1, x.value, y.value, 0)
        T.XTestFakeButtonEvent(self.display, 1, 1, 0)
        T.XTestFakeButtonEvent(self.display, 1, 0, 0)
        X.XSync(self.display, 0)
        time.sleep(0.6)  # past the double-click wait

    def key(self, name, *held):
        def code(key):
            found = X.XKeysymToKeycode(self.display, X.XStringToKeysym(key.encode()))
            if not found:
                raise SystemExit(f"the layout has no {key}")
            return found
        for modifier in held:
            T.XTestFakeKeyEvent(self.display, code(modifier), 1, 0)
        T.XTestFakeKeyEvent(self.display, code(name), 1, 0)
        T.XTestFakeKeyEvent(self.display, code(name), 0, 0)
        for modifier in held:
            T.XTestFakeKeyEvent(self.display, code(modifier), 0, 0)
        X.XSync(self.display, 0)
        time.sleep(0.15)

    def picture(self, window=None):
        window = window or self.window(GLOBE)
        root, x, y, width, height, border, depth = UL(), I(), I(), U(), U(), U(), U()
        X.XGetGeometry(self.display, window, *map(C.byref, (root, x, y, width, height, border,
                                                            depth)))
        image = X.XGetImage(self.display, window, 0, 0, width, height, ~0 & (2**64 - 1), 2)
        if not image:
            raise SystemExit("could not capture the window")
        return C.string_at(image.contents.data,
                           image.contents.bytes_per_line * image.contents.height)

    def settled(self):
        """The picture once two captures half a second apart agree."""
        before = self.picture()
        for _ in range(40):
            time.sleep(0.5)
            after = self.picture()
            if after == before:
                return after
            before = after
        raise SystemExit("the picture never settled")

    def running(self):
        time.sleep(0.3)
        return self.program.poll() is None

    def exited_cleanly(self):
        try:
            return self.program.wait(timeout=5) == 0
        except subprocess.TimeoutExpired:
            return False

    def end(self):
        if self.program.poll() is None:
            self.program.terminate()
            self.program.wait()


def run(program, managed, layouts):
    s = Session(program)
    try:
        start = s.settled()
        s.key("Right")
        turned = s.settled()
        report("CONTROL", "Right turns the globe", turned != start)
        s.key("Left")
        report("CONTROL", "Left puts back the same picture", s.settled() == start)

        for name, held in (("Escape", ()), ("q", ()), ("q", ("Shift_L",)), ("q", ("Alt_L",)),
                           ("b", ("Alt_L",)), ("b", ("Control_L",)), ("Right", ("Alt_L",))):
            s.key(name, *held)
            pressed = "-".join((*held, name))
            alive = s.running()
            report("CHECK", f"{pressed} does nothing", alive and s.settled() == start)
            if not alive:
                return

        s.key("question", "Shift_L")
        report("CHECK", "? shows the controls list and not Find",
               s.settled() != start and not mapped(s, FIND))
        s.key("Escape")
        report("CHECK", "Escape closes the controls list", s.running() and s.settled() == start)
        s.key("m")
        s.key("Escape")
        report("CHECK", "Escape in Measure keeps the program", s.running())

        s.key("f")
        report("CONTROL", "the open Find window is seen", s.until(lambda: mapped(s, FIND), 3))
        report("CHECK", "Find takes the keyboard",
               s.until(lambda: s.focus() == s.window(FIND), 3))
        for letter in "qatar":
            s.key(letter)
        window = s.window(FIND)
        globe, listed = s.settled(), s.picture(window)
        # Not Alt-Tab or Alt-Escape: window managers take those. test_x11_keys has all of them.
        for name, held in (("Return", "Alt_L"), ("Return", "Control_L"), ("Escape", "Control_L"),
                           ("BackSpace", "Control_L"), ("Tab", "Control_L")):
            s.key(name, held)
            report("CHECK", f"{held}-{name} does nothing in Find",
                   mapped(s, FIND) and s.picture(window) == listed and s.settled() == globe)
        s.key("Return")
        s.key("Escape")
        report("CHECK", "Escape closes Find", s.running() and not mapped(s, FIND))
        chosen = s.settled()  # now, because Find may have covered part of the globe
        report("CONTROL", "Find turned the globe to Qatar", chosen != start)
        if managed:
            report("CHECK", "the globe has the keyboard again",
                   s.until(lambda: s.focus() == s.window(GLOBE), 3))
        s.key("Escape")
        report("CHECK", "Escape on the globe keeps the selected place",
               s.running() and s.settled() == chosen)
        s.key("b")
        report("CHECK", "plain keys work after Find", s.settled() != chosen)
        s.key("f")
        s.key("q", "Control_L")
        report("CHECK", "Ctrl-Q in Find quits, exit status 0", s.exited_cleanly())
    finally:
        s.end()

    s = Session(program)
    try:
        s.key("q", "Control_L")
        report("CHECK", "Ctrl-Q on the globe quits, exit status 0", s.exited_cleanly())
    finally:
        s.end()

    for layout in layouts:
        subprocess.run(["setxkbmap", layout], check=True)
        s = Session(program)
        try:
            start = s.settled()
            s.key("question", "Shift_L")
            report("CHECK", f"layout {layout}: ? shows the controls list",
                   s.settled() != start and not mapped(s, FIND))
        finally:
            s.end()
    if layouts:
        subprocess.run(["setxkbmap", "us"], check=True)


def mapped(session, name):
    """Whether a window of that name is on the screen: its picture can be taken only then."""
    window = session.window(name)
    if not window:
        return False
    X.XSync(session.display, 0)
    return bool(X.XGetImage(session.display, window, 0, 0, 1, 1, ~0 & (2**64 - 1), 2))


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("program")
    parser.add_argument("--wm", help="command that starts a window manager")
    parser.add_argument("--layouts", default="", help="comma-separated setxkbmap layouts")
    options = parser.parse_args()
    layouts = [name for name in options.layouts.split(",") if name]
    if layouts and not shutil.which("setxkbmap"):
        raise SystemExit("--layouts needs setxkbmap")
    manager = subprocess.Popen(options.wm.split()) if options.wm else None
    try:
        if manager:
            time.sleep(1)
            if manager.poll() is not None:
                raise SystemExit("the window manager exited")
        run(options.program, manager is not None, layouts)
    finally:
        if manager and manager.poll() is None:
            manager.terminate()
            manager.wait()
    print(f"controls failed {failed['CONTROL']}, checks failed {failed['CHECK']}")
    return 2 if failed["CONTROL"] else int(failed["CHECK"] > 0)


if __name__ == "__main__":
    sys.exit(main())
