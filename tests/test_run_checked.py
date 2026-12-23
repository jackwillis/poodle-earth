# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""Tests for tests/run_checked.py, including the two false passes #277 describes."""
from pathlib import Path
import subprocess
import sys
import unittest

CHECKER = Path(__file__).resolve().parent / "run_checked.py"


def run(*args):
    return subprocess.run([sys.executable, str(CHECKER), *args], capture_output=True, text=True)


def fake(output, status):
    """A command that prints `output` and exits with `status`."""
    code = f"import sys; sys.stdout.write({output!r}); sys.exit({status})"
    return [sys.executable, "-c", code]


class RunChecked(unittest.TestCase):
    def test_valid_output_and_zero_exit_pass(self):
        result = run("--json-int", "frames", "100", "199", "--", *fake('{"frames": 113}', 0))
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn('"frames": 113', result.stdout)

    def test_nonzero_exit_fails_even_with_valid_output(self):
        result = run("--json-int", "frames", "100", "199", "--", *fake('{"frames": 113}', 3))
        self.assertEqual(result.returncode, 1)
        self.assertIn("exit status 3", result.stderr)

    def test_misleading_frame_count_fails_with_zero_exit(self):
        # The old regex "frames": 1[0-9][0-9] matched the start of 1500.
        result = run("--json-int", "frames", "100", "199", "--", *fake('{"frames": 1500}', 0))
        self.assertEqual(result.returncode, 1)
        self.assertIn("frames is 1500", result.stderr)

    def test_non_integer_and_missing_values_fail(self):
        for output in ('{"frames": "113"}', '{"frames": 113.0}', '{"other": 1}', "frames 113",
                       '{"frames": true}'):
            with self.subTest(output=output):
                self.assertEqual(run("--json-int", "frames", "100", "199", "--",
                                     *fake(output, 0)).returncode, 1)

    def test_regex_must_match_a_line_start_and_exit_must_be_zero(self):
        self.assertEqual(run("--regex", "Usage: x", "--", *fake("Usage: x\n", 0)).returncode, 0)
        self.assertEqual(run("--regex", "^Usage: x", "--", *fake("Usage: x\n", 0)).returncode, 0)
        self.assertEqual(run("--regex", "Usage: x", "--", *fake("Usage: x\n", 2)).returncode, 1)
        self.assertEqual(run("--regex", "Usage: x", "--", *fake("No Usage: x\n", 0)).returncode, 1)


if __name__ == "__main__":
    unittest.main()
