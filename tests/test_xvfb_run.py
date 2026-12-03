# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""The private-X-server launcher: exit status, one server per run, and teardown."""
import os
from pathlib import Path
import signal
import subprocess
import sys
import tempfile
import time
import unittest

LAUNCHER = Path(__file__).with_name("xvfb_run.py")


def launch(code, *args):
    return subprocess.Popen([sys.executable, str(LAUNCHER), "--", sys.executable, "-c", code, *args],
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)


def wait_for(condition, seconds=30):
    deadline = time.monotonic() + seconds
    while not condition():
        if time.monotonic() > deadline:
            return False
        time.sleep(.01)
    return True


def alive(pid):
    try:
        os.kill(pid, 0)
        return True
    except ProcessLookupError:
        return False


class Launcher(unittest.TestCase):
    def test_passes_the_exit_status_through(self):
        process = launch("import sys; sys.exit(7)")
        process.communicate(timeout=60)
        self.assertEqual(process.returncode, 7)

    def test_server_does_not_reset_between_clients(self):
        # A reset forgets every atom a client created. It also drops connections still being
        # set up, which made a test application fail to start behind a short-lived helper.
        code = """if True:
            import ctypes, sys
            x = ctypes.CDLL('libX11.so.6')
            x.XOpenDisplay.restype = ctypes.c_void_p
            x.XCloseDisplay.argtypes = [ctypes.c_void_p]
            x.XInternAtom.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_int]
            x.XInternAtom.restype = ctypes.c_ulong
            first = x.XOpenDisplay(None)
            made = x.XInternAtom(first, b'GLOBE_RESET_PROBE', 0)
            x.XCloseDisplay(first)  # the only client
            second = x.XOpenDisplay(None)
            found = x.XInternAtom(second, b'GLOBE_RESET_PROBE', 1)  # only if it exists
            sys.exit(0 if made and found == made else 3)
        """
        process = launch(code)
        _, errors = process.communicate(timeout=60)
        self.assertEqual(process.returncode, 0, errors)

    def test_concurrent_runs_get_their_own_servers(self):
        # Every command holds its server until all of them have reported, so no number can be
        # reused after an earlier run ends.
        with tempfile.TemporaryDirectory() as temp:
            code = ("import os, sys, time\n"
                    "from pathlib import Path\n"
                    "root = Path(sys.argv[1])\n"
                    "(root / str(os.getpid())).write_text(os.environ['DISPLAY'])\n"
                    "while not (root / 'release').exists(): time.sleep(.01)\n")
            processes = [launch(code, temp) for _ in range(4)]
            reports = lambda: [p.read_text() for p in Path(temp).iterdir()]
            try:
                self.assertTrue(wait_for(lambda: len([r for r in reports() if r]) == 4))
                self.assertEqual(len(set(reports())), 4, reports())
            finally:
                (Path(temp) / "release").touch()
                for process in processes:
                    process.communicate(timeout=60)
            self.assertEqual([p.returncode for p in processes], [0] * 4)

    def test_term_stops_the_command_and_the_server(self):
        with tempfile.TemporaryDirectory() as temp:
            report = Path(temp) / "pids"
            code = ("import os, sys, time\n"
                    "open(sys.argv[1], 'w').write(f'{os.getpid()} {os.getppid()}\\n')\n"
                    "time.sleep(60)\n")
            process = launch(code, str(report))
            self.assertTrue(wait_for(lambda: report.exists() and report.read_text().endswith("\n")))
            command, launcher = map(int, report.read_text().split())
            children = Path(f"/proc/{launcher}/task/{launcher}/children")
            servers = [int(p) for p in children.read_text().split() if int(p) != command] \
                if children.exists() else []
            if children.exists():
                self.assertEqual(len(servers), 1, "the launcher's server was not found")
            process.terminate()
            process.communicate(timeout=60)
            self.assertEqual(process.returncode, 128 + signal.SIGTERM)
            for pid in [command, *servers]:
                self.assertFalse(alive(pid), f"process {pid} was left running")


if __name__ == "__main__":
    unittest.main()
