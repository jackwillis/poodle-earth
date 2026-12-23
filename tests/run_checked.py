#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""Run a command and pass only if it exits 0 and its standard output passes every check.

ctest's PASS_REGULAR_EXPRESSION ignores the exit status, so a test using it can pass while the
application fails (#277). This wrapper checks the status first.

    run_checked.py [--regex PATTERN] [--json-int KEY MIN MAX] -- COMMAND [ARG ...]

--regex PATTERN       PATTERN must match at the start of some line of standard output.
--json-int KEY A B    standard output is one JSON object whose KEY is an integer from A to B.
Both options may be repeated. The command's output is echoed so ctest logs keep it.
"""
import argparse
import json
import re
import subprocess
import sys


def check(status, out, regexes, ints):
    """Return the list of problems; empty means pass."""
    problems = []
    if status != 0:
        problems.append(f"exit status {status}, expected 0")
    for pattern in regexes:
        if not re.search(pattern, out, re.MULTILINE):
            problems.append(f"no line starts with /{pattern}/")
    if ints:
        try:
            data = json.loads(out)
        except ValueError as error:
            return problems + [f"output is not one JSON object: {error}"]
        if not isinstance(data, dict):
            return problems + ["output is not one JSON object"]
        for key, low, high in ints:
            value = data.get(key)
            if type(value) is not int:
                problems.append(f"{key} is {value!r}, expected an integer")
            elif not low <= value <= high:
                problems.append(f"{key} is {value}, expected {low} to {high}")
    return problems


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--regex", action="append", default=[])
    parser.add_argument("--json-int", nargs=3, action="append", default=[],
                        metavar=("KEY", "MIN", "MAX"))
    parser.add_argument("command", nargs=argparse.REMAINDER)
    args = parser.parse_args(argv)
    command = args.command[1:] if args.command[:1] == ["--"] else args.command
    if not command:
        parser.error("no command given")
    ints = [(key, int(low), int(high)) for key, low, high in args.json_int]
    result = subprocess.run(command, stdout=subprocess.PIPE, text=True)
    sys.stdout.write(result.stdout)
    problems = check(result.returncode, result.stdout, [r"^" + p.lstrip("^") for p in args.regex], ints)
    for problem in problems:
        print(f"run_checked: {problem}", file=sys.stderr)
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
