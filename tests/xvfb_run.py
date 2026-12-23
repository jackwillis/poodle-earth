# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""Run one command under its own private Xvfb server.

Used by CTest in place of xvfb-run, whose behaviour differs by distribution: some versions
pick display numbers by looking for lock files (concurrent tests then share one server) and
always sleep before starting the command. Here Xvfb chooses a free display itself and
reports it once it accepts connections (-displayfd), so nothing is guessed or slept.
Only a client holding this run's cookie can connect.

The server also runs with -noreset. By default it resets when its last client disconnects
and drops connections still being set up, so a short-lived helper client that connects
before the application under test can make the application fail to open the display.

On SIGTERM, SIGINT or SIGHUP the command and then the server are stopped and reaped. The
launcher owns those two processes only: the command is responsible for its own children.
"""
import argparse
import os
from pathlib import Path
import secrets
import select
import signal
import subprocess
import sys
import tempfile
import time

START_TIMEOUT_S = 30
XAUTH_TIMEOUT_S = 10
# The acceptance scenario's own teardown after SIGTERM can take about 13 seconds
# (docs/x11-acceptance.md).
CLIENT_GRACE_S = 15
SERVER_GRACE_S = 5


class Interrupted(Exception):
    def __init__(self, number):
        super().__init__(number)
        self.number = number


# The signal handler only records. Raising from it could skip the assignment of a process just
# started, or abandon teardown on a second signal, and either would leave a process running.
received = []


def interrupt(number, _frame):
    received.append(number)


def check_interrupted():
    if received:
        raise Interrupted(received[0])


def stop(process, grace):
    if process is None or process.poll() is not None:
        return
    process.terminate()
    try:
        process.wait(timeout=grace)
    except subprocess.TimeoutExpired:
        process.kill()
        process.wait()


def read_display(descriptor):
    """The display number Xvfb writes when ready, or None if it exits or stays silent."""
    text = b""
    deadline = time.monotonic() + START_TIMEOUT_S
    while not text.endswith(b"\n"):
        check_interrupted()
        left = deadline - time.monotonic()
        if left <= 0:
            return None
        if not select.select([descriptor], [], [], min(left, .05))[0]:
            continue
        chunk = os.read(descriptor, 32)
        if not chunk:
            return None
        text += chunk
    return int(text)


def run(screen, log_path, command, directory):
    authority = directory / "Xauthority"
    authority.touch(mode=0o600)
    cookie = secrets.token_hex(16)

    def add_cookie(display):
        subprocess.run(["xauth", "-f", str(authority), "source", "-"], check=True, text=True,
                       input=f"add {display} . {cookie}\n", capture_output=True,
                       timeout=XAUTH_TIMEOUT_S)

    # The server loads the cookie before its display number is known; it ignores the name.
    add_cookie(":0")
    server = client = None
    try:
        check_interrupted()
        with open(log_path, "wb") as log:
            ready, report = os.pipe()
            try:
                server = subprocess.Popen(
                    ["Xvfb", "-displayfd", str(report), "-screen", "0", screen, "-noreset",
                     "-nolisten", "tcp", "-auth", str(authority)],
                    pass_fds=(report,), stdout=log, stderr=subprocess.STDOUT)
                os.close(report)
                report = None
                number = read_display(ready)
            finally:
                os.close(ready)
                if report is not None:
                    os.close(report)
        if number is None:
            print("xvfb_run: Xvfb did not start", file=sys.stderr)
            return 125
        add_cookie(f":{number}")
        check_interrupted()
        client = subprocess.Popen(command, env=dict(os.environ, DISPLAY=f":{number}",
                                                    XAUTHORITY=str(authority)))
        while client.poll() is None:
            check_interrupted()
            try:
                client.wait(timeout=.05)
            except subprocess.TimeoutExpired:
                pass
        status = client.returncode
        return status if status >= 0 else 128 - status
    finally:
        stop(client, CLIENT_GRACE_S)
        stop(server, SERVER_GRACE_S)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--screen", default="800x600x24", help="WIDTHxHEIGHTxDEPTH")
    parser.add_argument("--log", type=Path, help="keep the Xvfb output here")
    parser.add_argument("command", nargs=argparse.REMAINDER, help="-- command [arguments]")
    args = parser.parse_args()
    command = args.command[1:] if args.command[:1] == ["--"] else args.command
    if not command:
        parser.error("no command")
    signal.signal(signal.SIGTERM, interrupt)
    signal.signal(signal.SIGINT, interrupt)
    if signal.getsignal(signal.SIGHUP) != signal.SIG_IGN:  # leave nohup in effect
        signal.signal(signal.SIGHUP, interrupt)
    with tempfile.TemporaryDirectory(prefix="poodle-xvfb-") as temp:
        log = args.log or Path(temp) / "xvfb.log"
        try:
            status = run(args.screen, log, command, Path(temp))
        except Interrupted as signalled:
            return 128 + signalled.number
        # Server output is noise on success and the first thing wanted on failure.
        if status != 0 and log.exists():
            sys.stdout.flush()
            sys.stderr.write(f"--- Xvfb output (exit {status}) ---\n"
                             + log.read_text(errors="replace")[-4000:])
        return status


if __name__ == "__main__":
    sys.exit(main())
