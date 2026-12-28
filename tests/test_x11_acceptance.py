# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""One external border-toggle scenario. No renderer imports or application stats."""
import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import platform
import signal
import subprocess
import sys
import time


class SetupError(RuntimeError):
    pass


class Interrupted(RuntimeError):
    pass


class X11Driver:
    """Only the operations this scenario uses; subprocess timeouts bound Xlib calls."""
    def __init__(self, adapter, binary, output):
        self.adapter = adapter
        self.log = (output / "application.log").open("wb")
        try:
            self.process = subprocess.Popen([binary, "--size", "640x480"],
                                            stdout=self.log, stderr=subprocess.STDOUT)
        except BaseException:
            self.log.close()
            raise
        self.last_capture = None

    def call(self, operation):
        result = subprocess.run([self.adapter, operation], capture_output=True, timeout=3)
        if result.returncode == 3:
            return None
        if result.returncode:
            raise SetupError(f"adapter {operation}: exit {result.returncode}: "
                             f"{result.stderr.decode(errors='replace')}")
        return result.stdout

    def capture(self):
        if self.process.poll() is not None:
            raise SetupError(f"application exited early: {self.process.returncode}")
        raw = self.call("capture")
        if raw is not None:
            self.last_capture = raw
        elif self.last_capture is not None:
            raise SetupError("window disappeared after discovery")
        return raw

    def key(self, key):
        if self.call(key) is None:
            raise SetupError("window disappeared before key delivery")

    def close(self):
        try:
            if self.process.poll() is None:
                try:
                    self.key("quit")
                    self.process.wait(timeout=3)
                except (SetupError, OSError, subprocess.TimeoutExpired):
                    self.process.terminate()
                    try:
                        self.process.wait(timeout=2)
                    except subprocess.TimeoutExpired:
                        self.process.kill()
                        self.process.wait(timeout=2)
        finally:
            self.log.close()


def image(raw):
    magic, dimensions, maximum, pixels = raw.split(b"\n", 3)
    width, height = map(int, dimensions.split())
    if magic != b"P6" or maximum != b"255" or height != 480 or not 640 <= width <= 1000:
        raise SetupError(f"unexpected capture header: {magic!r} {dimensions!r} {maximum!r}")
    if len(pixels) != width * height * 3:
        raise SetupError("truncated capture")
    return width, pixels


def projected(lon, lat):
    # Independently specified orthographic view: north up, centre 20N 0E,
    # 640x480 pane, radius 192. No app camera, atlas or framebuffer is consulted.
    lon, lat, centre = map(math.radians, (lon, lat, 20))
    return (round(320 + 192 * math.cos(lat) * math.sin(lon)),
            round(240 - 192 * (math.sin(lat) * math.cos(centre)
                              - math.cos(lat) * math.cos(lon) * math.sin(centre))))


def observe(raw):
    width, pixels = image(raw)

    def rgb(x, y):
        i = (y * width + x) * 3
        return tuple(pixels[i:i + 3])

    def border(colour):
        return all(abs(a - b) <= 3 for a, b in zip(colour, (156, 150, 132)))

    # Libya/Egypt's straight inland boundary is 25E. Avoid the Siwa bend,
    # country/city label anchors and the graticule at 20N/30N/30E.
    hits = []
    for lat in (23, 24, 25):
        x, y = projected(25, lat)
        hits.append(sum(border(rgb(xx, yy)) for yy in range(y - 2, y + 3)
                        for xx in range(x - 2, x + 3)))
    # Broad, independent colour predicates at inland Sahara and Atlantic points.
    land = rgb(*projected(3, 24))
    ocean = rgb(*projected(-32, 3))
    globe = (land[0] > 200 and land[1] > 180 and 100 < land[2] < 180
             and ocean[2] > ocean[0] + 15 and ocean[2] > ocean[1])
    return {"border_hits": hits, "sahara_rgb": land, "atlantic_rgb": ocean,
            "globe_present": globe}


def wait_for(driver, visible, output, phase, timeout, check_interrupted=lambda: None):
    deadline = time.monotonic() + timeout
    observed = None
    while time.monotonic() < deadline:
        check_interrupted()
        raw = driver.capture()
        check_interrupted()
        if raw is not None:
            observed = observe(raw)
            matches = (all(n >= 1 for n in observed["border_hits"]) if visible
                       else all(n == 0 for n in observed["border_hits"]))
            if observed["globe_present"] and matches:
                (output / f"{phase}.ppm").write_bytes(raw)
                return observed
        time.sleep(.05)
    check_interrupted()
    if observed is None:
        raise SetupError(f"window never discovered before {phase} deadline")
    raise AssertionError(json.dumps({"phase": phase, "expected":
                         "globe and border present" if visible else "globe and border absent",
                         "observed": observed}))


def base_provenance():
    source = Path(__file__).resolve().parents[1]
    revision = subprocess.run(["git", "-C", str(source), "rev-parse", "HEAD"],
                              capture_output=True, text=True, timeout=3)
    working_tree = subprocess.run(
        ["git", "-C", str(source), "status", "--porcelain", "--untracked-files=no"],
        capture_output=True, text=True, timeout=3)
    # A missing Git repository is unknown, not a clean working tree.
    return {"base_revision": revision.stdout.strip() if revision.returncode == 0 else None,
            "base_working_tree": working_tree.stdout if working_tree.returncode == 0 else None}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("binary")
    parser.add_argument("adapter")
    parser.add_argument("output", type=Path)
    parser.add_argument("--timeout", type=float, default=20)
    parser.add_argument("--mutation-record", type=Path)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    binary = str(Path(args.binary).resolve())
    result = {"platform": platform.platform(), "python": sys.version,
              "display": os.environ.get("DISPLAY"), "binary": binary,
              "input_boundary": "XSendEvent KeyPress: app dispatch/presentation; no focus/server routing",
              "expected": "Libya/Egypt border present, absent after b, restored after second b",
              "applied_mutation": None}
    driver = None
    status = 0
    termination_requested = False

    def request_termination(_number, _frame):
        # Never raise asynchronously: Popen must finish assigning its child handle, and
        # repeated TERM must not interrupt the bounded teardown or evidence write.
        nonlocal termination_requested
        termination_requested = True

    def check_interrupted():
        if termination_requested:
            raise Interrupted("SIGTERM requested")

    previous_handler = signal.signal(signal.SIGTERM, request_termination)
    try:
        result["binary_sha256"] = hashlib.sha256(Path(binary).read_bytes()).hexdigest()
        if args.mutation_record:
            mutation = json.loads(args.mutation_record.read_text())
            result.update(base_revision=mutation["base_revision"],
                          base_working_tree=mutation["base_working_tree"],
                          applied_mutation=mutation)
            if mutation["mutated_binary_sha256"] != result["binary_sha256"]:
                raise SetupError("mutation record does not identify this binary")
        else:
            result.update(base_provenance())
        check_interrupted()
        driver = X11Driver(str(Path(args.adapter).resolve()), binary, args.output)
        result["before"] = wait_for(driver, True, args.output, "before", args.timeout,
                                    check_interrupted)
        driver.key("b")
        result["after"] = wait_for(driver, False, args.output, "after", args.timeout,
                                   check_interrupted)
        driver.key("b")
        result["restored"] = wait_for(driver, True, args.output, "restored", args.timeout,
                                      check_interrupted)
        result["status"] = "pass"
    except Interrupted as error:
        result.update(status="interrupted", error=str(error))
        status = 128 + signal.SIGTERM
    except AssertionError as error:
        result.update(status="assertion_failure", error=str(error))
        status = 1
    except (SetupError, OSError, ValueError, KeyError, TypeError, subprocess.TimeoutExpired) as error:
        result.update(status="setup_or_driver_failure", error=str(error))
        status = 2
    finally:
        try:
            if driver:
                try:
                    try:
                        if driver.last_capture:
                            (args.output / "last-window.ppm").write_bytes(driver.last_capture)
                    finally:
                        driver.close()
                    result["application_exit"] = driver.process.returncode
                    if status == 0 and driver.process.returncode != 0:
                        result.update(status="setup_or_driver_failure", error="nonzero application exit")
                        status = 2
                except (OSError, subprocess.TimeoutExpired) as error:
                    result["teardown_error"] = str(error)
                    if status != 128 + signal.SIGTERM:
                        result["status"] = "setup_or_driver_failure"
                        status = 2
            if termination_requested:
                result.update(status="interrupted", error="SIGTERM requested")
                status = 128 + signal.SIGTERM
            (args.output / "result.json").write_text(json.dumps(result, indent=2) + "\n")
        finally:
            signal.signal(signal.SIGTERM, previous_handler)
    print(json.dumps(result, indent=2))
    return status


if __name__ == "__main__":
    sys.exit(main())
