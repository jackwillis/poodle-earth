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
import subprocess
import sys
import time


class SetupError(RuntimeError):
    pass


class X11Driver:
    """Only the operations this scenario uses; subprocess timeouts bound Xlib calls."""
    def __init__(self, adapter, binary, output):
        self.adapter = adapter
        self.log = (output / "application.log").open("wb")
        self.process = subprocess.Popen([binary, "--size", "640x480"],
                                        stdout=self.log, stderr=subprocess.STDOUT)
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
        return raw

    def key(self, key):
        if self.call(key) is None:
            raise SetupError("window disappeared before key delivery")

    def close(self):
        try:
            if self.process.poll() is None:
                try:
                    self.key("q")
                    self.process.wait(timeout=3)
                except (SetupError, subprocess.TimeoutExpired):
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


def wait_for(driver, visible, output, phase, timeout):
    deadline = time.monotonic() + timeout
    observed = None
    while time.monotonic() < deadline:
        raw = driver.capture()
        if raw is not None:
            observed = observe(raw)
            matches = (all(n >= 1 for n in observed["border_hits"]) if visible
                       else all(n == 0 for n in observed["border_hits"]))
            if observed["globe_present"] and matches:
                (output / f"{phase}.ppm").write_bytes(raw)
                return observed
        time.sleep(.05)
    raise AssertionError(json.dumps({"phase": phase, "expected":
                         "globe and border present" if visible else "globe and border absent",
                         "observed": observed}))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("binary")
    parser.add_argument("adapter")
    parser.add_argument("output", type=Path)
    parser.add_argument("--timeout", type=float, default=20)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    binary = str(Path(args.binary).resolve())
    result = {"platform": platform.platform(), "python": sys.version,
              "display": os.environ.get("DISPLAY"), "binary": binary,
              "revision": subprocess.run(["git", "rev-parse", "HEAD"],
                                         capture_output=True, text=True, timeout=3).stdout.strip(),
              "input_boundary": "XSendEvent KeyPress: app dispatch/presentation; no focus/server routing",
              "expected": "Libya/Egypt border present, absent after b, restored after second b"}
    driver = None
    status = 0
    try:
        result["binary_sha256"] = hashlib.sha256(Path(binary).read_bytes()).hexdigest()
        result["working_tree"] = subprocess.run(
            ["git", "status", "--porcelain", "--untracked-files=no"],
            capture_output=True, text=True, timeout=3).stdout
        driver = X11Driver(str(Path(args.adapter).resolve()), binary, args.output)
        result["before"] = wait_for(driver, True, args.output, "before", args.timeout)
        driver.key("b")
        result["after"] = wait_for(driver, False, args.output, "after", args.timeout)
        driver.key("b")
        result["restored"] = wait_for(driver, True, args.output, "restored", args.timeout)
        result["status"] = "pass"
    except AssertionError as error:
        result.update(status="assertion_failure", error=str(error))
        status = 1
    except (SetupError, OSError, ValueError, subprocess.TimeoutExpired) as error:
        result.update(status="setup_or_driver_failure", error=str(error))
        status = 2
    finally:
        if driver:
            if driver.last_capture:
                (args.output / "last-window.ppm").write_bytes(driver.last_capture)
            try:
                driver.close()
                result["application_exit"] = driver.process.returncode
                if status == 0 and driver.process.returncode != 0:
                    result.update(status="setup_or_driver_failure", error="nonzero application exit")
                    status = 2
            except (OSError, subprocess.TimeoutExpired) as error:
                result.update(status="setup_or_driver_failure", teardown_error=str(error))
                status = 2
        (args.output / "result.json").write_text(json.dumps(result, indent=2) + "\n")
    print(json.dumps(result, indent=2))
    return status


if __name__ == "__main__":
    sys.exit(main())
