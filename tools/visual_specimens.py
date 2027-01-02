#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""Matched pictures of settled views from the real X11 reader, for editorial review.

Each view is one trace: center a latitude and longitude north up, zoom in N steps, choose a look.
Every program given runs the same trace at the same pane size on its own private Xvfb display, and
the picture is taken once two captures 0.4 s apart are the same. Nothing is drawn or retouched here.

  tools/visual_specimens.py OUT --program main=../main/build/poodle-earth \\
      --program candidate=build/poodle-earth [--only europe] [--jobs 4]
  tools/visual_specimens.py OUT --program "rank4=build/poodle-earth --rivers rivers.gatl" \\
      --view rhine:50,8:13:map:640x480

Needs Xvfb, Pillow with XCB, and the X server's own bitmap fonts (Debian: xfonts-75dpi,
xfonts-100dpi, xfonts-base). Pictures show this X server's fonts, not a Macintosh's. They are
evidence of content and layout, not of speed or of any hardware.
"""
import argparse
import hashlib
import json
import os
import pathlib
import shlex
import subprocess
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor

from PIL import ImageChops, ImageGrab

# name: (latitude, longitude)
REGIONS = {
    "atlantic": (25, -30),
    "europe": (49, 12),
    "africa": (4, 19),
    "middle-east": (31, 42),
    "south-asia": (22, 80),
    "east-asia": (34, 118),
    "southeast-asia": (2, 113),
    "oceania": (-27, 145),
    "north-america": (40, -95),
    "central-america": (16, -82),
    "south-america": (-16, -60),
}
ZOOMS = {"globe": 0, "continent": 6, "region": 13}
LOOKS = ("map", "relief")
SIZES = ((640, 480), (1024, 768), (1600, 1200))


def plan():
    """Every region, zoom and look at 640x480; three regions again at the larger sizes, Map."""
    for region in REGIONS:
        for zoom in ZOOMS:
            for look in LOOKS:
                yield region, zoom, look, SIZES[0]
    for region in ("europe", "east-asia", "north-america"):
        for zoom in ("globe", "continent"):
            for size in SIZES[1:]:
                yield region, zoom, "map", size


def custom(text):
    """NAME:LAT,LON:STEPS:LOOK:WxH"""
    name, center, steps, look, size = text.split(":")
    if look not in LOOKS:
        raise argparse.ArgumentTypeError(f"look is one of {LOOKS}")
    REGIONS[name] = tuple(float(v) for v in center.split(","))
    ZOOMS[f"step{int(steps)}"] = int(steps)
    return name, f"step{int(steps)}", look, tuple(int(v) for v in size.split("x"))


def trace(region, zoom, look):
    lat, lon = REGIONS[region]
    lines = ["tick 100"]
    if look == "relief":
        lines.append("key 150 style")
    # `found` turns the globe to an anchor; clearing the selection leaves the view alone.
    lines += [f"found 200 place 0 {lat} {lon}", "picked none"]
    lines += [f"key {300 + 50 * i} zoom_in" for i in range(ZOOMS[zoom])]
    return "\n".join(lines) + "\n"


def capture(program, script, size, display):
    """One settled picture of the globe pane, and the camera the program reports for it."""
    w, h = size
    # Room for the sidebar at the right and the tool window below.
    server = subprocess.Popen(["Xvfb", f":{display}", "-screen", "0", f"{w + 400}x{h + 300}x24"],
                              stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        socket = pathlib.Path(f"/tmp/.X11-unix/X{display}")
        for _ in range(100):
            if socket.exists():
                break
            time.sleep(0.05)
        command = [*program, "--size", f"{w}x{h}", "--script", script, "--strict-script"]
        env = {**os.environ, "DISPLAY": f":{display}"}
        replay = subprocess.run([*command, "--exit-when-done", "--stats"], env=env, check=True,
                                stdout=subprocess.PIPE, text=True, timeout=30)
        app = subprocess.Popen(command, env=env)
        time.sleep(1.5)  # past the settle delay, so that two equal captures mean a settled view
        last, picture = None, None
        for _ in range(20):
            now = ImageGrab.grab(bbox=(0, 0, w, h), xdisplay=f":{display}").convert("RGB")
            if last is not None and now.getcolors(1) is None and \
                    ImageChops.difference(now, last).getbbox() is None:
                picture = now
                break
            last = now
            time.sleep(0.4)
        if app.poll() is not None or picture is None:
            raise RuntimeError(f"{program[0]}: no settled picture")
        app.terminate()
        app.wait()
        return picture, json.loads(replay.stdout).get("state", "not reported by this build")
    finally:
        server.terminate()
        server.wait()


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("out", type=pathlib.Path)
    parser.add_argument("--program", action="append", required=True, metavar="NAME=COMMAND")
    parser.add_argument("--only", action="append", help="a region; repeat for more")
    parser.add_argument("--view", action="append", type=custom,
                        metavar="NAME:LAT,LON:STEPS:LOOK:WxH", help="these views, not the plan")
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--first-display", type=int, default=200)
    args = parser.parse_args()
    programs = {n: shlex.split(c) for n, c in (p.split("=", 1) for p in args.program)}
    args.out.mkdir(parents=True, exist_ok=True)
    versions = {n: subprocess.run([p[0], "--version"], check=True, capture_output=True,
                                  text=True).stdout.strip() for n, p in programs.items()}
    jobs = [(name, *view) for view in args.view or plan() if not args.only or view[0] in args.only
            for name in programs]

    def run(item):
        number, (name, region, zoom, look, size) = item
        with tempfile.NamedTemporaryFile("w", suffix=".trace") as script:
            script.write(trace(region, zoom, look))
            script.flush()
            picture, state = capture(programs[name], script.name, size,
                                     args.first_display + number)
        file = f"{region}-{zoom}-{look}-{size[0]}x{size[1]}-{name}.png"
        picture.save(args.out / file, optimize=True)
        digest = hashlib.sha256(picture.tobytes()).hexdigest()
        return {"file": file, "program": name, "region": region, "center": REGIONS[region],
                "zoom": zoom, "zoom_steps": ZOOMS[zoom], "look": look, "size": size,
                "pixels_sha256": digest, "state": state}

    with ThreadPoolExecutor(args.jobs) as pool:
        plates = list(pool.map(run, enumerate(jobs)))
    (args.out / "manifest.json").write_text(
        json.dumps({"programs": versions, "commands": dict(p.split("=", 1) for p in args.program), "plates": plates}, indent=1) + "\n")
    print(f"{len(plates)} pictures in {args.out}")


if __name__ == "__main__":
    main()
