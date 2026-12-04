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

# Runs the launcher with shorter time limits, so the tests of those limits stay quick.
SHORTENED = """if True:
    import sys
    sys.path.insert(0, sys.argv[1])
    import xvfb_run
    xvfb_run.START_TIMEOUT_S, xvfb_run.CLIENT_GRACE_S = float(sys.argv[2]), 1
    sys.argv = ['xvfb_run', '--', *sys.argv[3:]]
    sys.exit(xvfb_run.main())
"""


def launch(code, *args):
    return subprocess.Popen([sys.executable, str(LAUNCHER), "--", sys.executable, "-c", code, *args],
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)


def launch_shortened(start_timeout, command, **env):
    return subprocess.Popen([sys.executable, "-c", SHORTENED, str(LAUNCHER.parent),
                             str(start_timeout), *command],
                            env=dict(os.environ, PYTHONDONTWRITEBYTECODE="1", **env),
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)


def silent_server(directory):
    """An `Xvfb` that records its process ID and never reports a display."""
    fake = Path(directory) / "Xvfb"
    fake.write_text(f"#!{sys.executable}\n"
                    "import os, time\n"
                    "open(os.environ['FAKE_PID'], 'w').write(f'{os.getpid()}\\n')\n"
                    "time.sleep(60)\n")
    fake.chmod(0o755)
    report = Path(directory) / "server-pid"
    return report, {"PATH": f"{directory}{os.pathsep}{os.environ['PATH']}", "FAKE_PID": str(report)}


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

    def test_server_refuses_a_client_without_the_cookie(self):
        code = """if True:
            import ctypes, os, sys
            x = ctypes.CDLL('libX11.so.6')
            x.XOpenDisplay.restype = ctypes.c_void_p
            authorized = x.XOpenDisplay(None)
            ctypes.CDLL(None).setenv(b'XAUTHORITY', os.devnull.encode(), 1)
            sys.exit(0 if authorized and not x.XOpenDisplay(None) else 3)
        """
        process = launch(code)
        _, errors = process.communicate(timeout=60)
        self.assertEqual(process.returncode, 0, errors)

    def test_gives_up_on_a_server_that_never_reports(self):
        with tempfile.TemporaryDirectory() as temp:
            report, env = silent_server(temp)
            process = launch_shortened(2, [sys.executable, "-c", "raise SystemExit(0)"], **env)
            _, errors = process.communicate(timeout=20)
            self.assertEqual(process.returncode, 125, errors)
            self.assertFalse(alive(int(report.read_text())), "the server was left running")

    def test_term_during_startup_stops_the_server(self):
        with tempfile.TemporaryDirectory() as temp:
            report, env = silent_server(temp)
            process = launch_shortened(30, [sys.executable, "-c", "pass"], **env)
            self.assertTrue(wait_for(lambda: report.exists() and report.read_text().endswith("\n")))
            process.terminate()
            process.communicate(timeout=20)
            self.assertEqual(process.returncode, 128 + signal.SIGTERM)
            self.assertFalse(alive(int(report.read_text())), "the server was left running")

    def test_repeated_term_does_not_interrupt_teardown(self):
        # The command ignores SIGTERM, so the launcher is still waiting for it when the second
        # signal arrives and has to kill it and then stop the server.
        with tempfile.TemporaryDirectory() as temp:
            report = Path(temp) / "pids"
            seen = Path(temp) / "term-seen"
            code = ("import os, signal, sys, time\n"
                    "signal.signal(signal.SIGTERM, lambda *_: open(sys.argv[2], 'w').close())\n"
                    "open(sys.argv[1], 'w').write(f'{os.getpid()} {os.getppid()}\\n')\n"
                    "while True: time.sleep(.01)\n")
            process = launch_shortened(30, [sys.executable, "-c", code, str(report), str(seen)])
            self.assertTrue(wait_for(lambda: report.exists() and report.read_text().endswith("\n")))
            command, launcher = map(int, report.read_text().split())
            children = Path(f"/proc/{launcher}/task/{launcher}/children")
            owned = [int(p) for p in children.read_text().split()] if children.exists() else [command]
            process.terminate()
            self.assertTrue(wait_for(seen.exists))
            process.terminate()
            process.communicate(timeout=20)
            self.assertEqual(process.returncode, 128 + signal.SIGTERM)
            for pid in owned:
                self.assertFalse(alive(pid), f"process {pid} was left running")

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
