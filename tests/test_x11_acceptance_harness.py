# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""Harness failure paths use tiny child processes; no X server or renderer is needed."""
import hashlib
import json
import os
from pathlib import Path
import signal
import subprocess
import sys
import tempfile
import time
import unittest

import check_x11_acceptance_mutations as mutations


SCENARIO = Path(__file__).with_name("test_x11_acceptance.py")


class CopySourceTests(unittest.TestCase):
    def test_preserves_build_inputs_and_skips_only_root_build_directories(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            source = root / "source"
            (source / "tools/build-helper").mkdir(parents=True)
            (source / "build-debug").mkdir()
            (source / "build").mkdir()
            (source / "tools/build-commit.txt").write_text("tracked build marker\n")
            (source / "tools/build-helper/input.txt").write_text("nested input\n")
            (source / "build-notes.txt").write_text("top-level file\n")
            (source / "build-debug/generated.txt").write_text("generated\n")
            (source / ".git").write_text("worktree pointer\n")
            mutations.copy_source(source, root / "copy")
            copy = root / "copy"
            for name in ("tools/build-commit.txt", "tools/build-helper/input.txt", "build-notes.txt"):
                self.assertEqual((copy / name).read_bytes(), (source / name).read_bytes())
            for name in ("build", "build-debug", ".git"):
                self.assertFalse((copy / name).exists(), name)


class ProcessTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.pid_file = self.root / "application.pid"
        self.capturing = self.root / "capturing"
        self.terminating = self.root / "terminating"
        self.application = self.root / "application.py"
        self.adapter = self.root / "adapter.py"
        self.output = self.root / "evidence"
        self.application.write_text(f"""#!{sys.executable}
import os
from pathlib import Path
import signal
import time
stopping = False
def stop(_number, _frame):
    global stopping
    stopping = True
    Path(os.environ['TEST_TERMINATING']).touch()
signal.signal(signal.SIGTERM, stop)
Path(os.environ['TEST_APP_PID']).write_text(str(os.getpid()))
deadline = time.monotonic() + 10
while not stopping and time.monotonic() < deadline:
    time.sleep(.01)
time.sleep(.3)
""")
        self.adapter.write_text(f"""#!{sys.executable}
import os
from pathlib import Path
import sys
if sys.argv[1] == 'capture':
    Path(os.environ['TEST_CAPTURING']).touch()
sys.exit(3)  # no mapped window; the quit key also cannot be delivered
""")
        self.application.chmod(0o755)
        self.adapter.chmod(0o755)
        self.env = dict(os.environ, TEST_APP_PID=str(self.pid_file),
                        TEST_CAPTURING=str(self.capturing), TEST_TERMINATING=str(self.terminating))
        self.process = None
        self.log = (self.root / "scenario.log").open("wb")
        self.addCleanup(self.log.close)
        self.addCleanup(self.cleanup_processes)

    def alive(self, pid):
        try:
            os.kill(pid, 0)
            return True
        except ProcessLookupError:
            return False

    def cleanup_processes(self):
        # Failure cleanup touches only the children identified by this test's own PID file.
        if self.pid_file.exists():
            pid = int(self.pid_file.read_text())
            if self.alive(pid):
                os.kill(pid, signal.SIGTERM)
        if self.process is not None and self.process.poll() is None:
            self.process.terminate()
            try:
                self.process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                self.process.kill()
                self.process.wait(timeout=2)
        if self.pid_file.exists():
            pid = int(self.pid_file.read_text())
            if self.alive(pid):
                os.kill(pid, signal.SIGKILL)

    def wait_path(self, path):
        deadline = time.monotonic() + 3
        while not path.exists() and time.monotonic() < deadline:
            if self.process.poll() is not None:
                break
            time.sleep(.01)
        self.assertTrue(path.exists(), (self.root / "scenario.log").read_text())

    def launch(self, timeout=".15", prefix=None, extra=()):
        command = prefix or [sys.executable, str(SCENARIO)]
        self.process = subprocess.Popen(
            [*command, str(self.application), str(self.adapter), str(self.output),
             "--timeout", timeout, *extra], stdout=self.log, stderr=subprocess.STDOUT, env=self.env)

    def finish(self, expected_exit, expected_status):
        self.assertEqual(self.process.wait(timeout=15), expected_exit,
                         (self.root / "scenario.log").read_text())
        result = json.loads((self.output / "result.json").read_text())
        self.assertEqual(result["status"], expected_status)
        self.assertEqual(result["application_exit"], 0)
        self.assertTrue(self.pid_file.exists())
        self.assertFalse(self.alive(int(self.pid_file.read_text())), "application was not reaped")
        self.assertNotIn("revision", result)
        self.assertNotIn("working_tree", result)
        return result

    def test_never_discovered_window_is_setup_failure_with_mutation_identity(self):
        binary_sha = hashlib.sha256(self.application.read_bytes()).hexdigest()
        record = {"mutation": "fixture", "base_revision": "a" * 40, "base_working_tree": "",
                  "source_before_sha256": "b" * 64, "source_after_sha256": "c" * 64,
                  "mutated_binary_sha256": binary_sha}
        record_path = self.root / "mutation.json"
        record_path.write_text(json.dumps(record))
        self.launch(extra=("--mutation-record", str(record_path)))
        result = self.finish(2, "setup_or_driver_failure")
        self.assertIn("window never discovered", result["error"])
        self.assertEqual(result["base_revision"], record["base_revision"])
        self.assertEqual(result["base_working_tree"], "")
        self.assertEqual(result["applied_mutation"], record)
        self.assertEqual(result["binary_sha256"], binary_sha)
        self.assertFalse((self.output / "last-window.ppm").exists())

    def test_missing_helper_still_reaps_the_application(self):
        self.launch(timeout="20")
        self.wait_path(self.pid_file)
        self.wait_path(self.capturing)
        self.adapter.unlink()
        self.finish(2, "setup_or_driver_failure")

    def test_term_during_observation_and_repeated_during_teardown(self):
        self.launch(timeout="20")
        self.wait_path(self.pid_file)
        self.wait_path(self.capturing)
        self.process.terminate()
        self.wait_path(self.terminating)
        self.process.terminate()  # must not interrupt the child's graceful reap/evidence write
        self.finish(143, "interrupted")

    def test_term_before_popen_returns_keeps_the_child_handle(self):
        wrapper = self.root / "constructor_term.py"
        wrapper.write_text(f"""import os
from pathlib import Path
import signal
import subprocess
import sys
import time
sys.path.insert(0, {str(SCENARIO.parent)!r})
import test_x11_acceptance as acceptance
original = subprocess.Popen
def launch(*args, **kwargs):
    child = original(*args, **kwargs)
    if args[0][0] == sys.argv[1]:
        deadline = time.monotonic() + 3
        while not Path(os.environ['TEST_APP_PID']).exists() and time.monotonic() < deadline:
            time.sleep(.01)
        os.kill(os.getpid(), signal.SIGTERM)
    return child
subprocess.Popen = launch
sys.exit(acceptance.main())
""")
        self.launch(timeout="20", prefix=[sys.executable, str(wrapper)])
        self.finish(143, "interrupted")


if __name__ == "__main__":
    unittest.main()
