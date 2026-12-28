#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""Count the reads a tiled elevation layer would need from a slow volume. A model, not a measurement.

A scripted journey turns and zooms a globe. Each settled view needs the tiles it shows, at the
coarsest level whose cells are at most MAX_CELL_PX at the middle of the view. Missing tiles are read
in file order, and tiles that are neighbours in the file share one seek. The drive has two numbers,
an average access time, charged for every seek however short, and a transfer rate. Nothing here opens a file, proposes a format, or times a Mac.

Usage: slow_volume_model.py [--json FILE]
"""
import argparse
import json
import math
from collections import OrderedDict

WIDTH, HEIGHT = 640, 480
STEP = 8  # one sample every STEP pixels; a tile seen only between samples is missed
MAX_CELL_PX = 4.0
LEVELS = (1, 2, 4, 8, 16)  # cells per degree: 1, 1/2, 1/4, 1/8, 1/16 degree
STORED = 0.4  # stored bytes per one-byte cell: tiled 0.25-degree result, docs/perf
DECODE_NS = 290  # per cell, whole-grid prototype decoder on the G4 (docs/perf/README.md)
# Rough period figures (https://home.ubalt.edu/abento/315/5multi/multimedia3.html): speed, KB/s, ms.
DRIVES = {"4x": (600_000, 0.150), "8x": (1_200_000, 0.100)}
TILES = (16, 32, 64, 128)
BUDGETS = (256 * 1024, 1024 * 1024, 4 * 1024 * 1024)  # decoded cells, one byte each
FPS = 15

# (seconds of movement, latitude, longitude, radius / shorter side). The view settles after each.
JOURNEY = (
    (0.0, 10, 10, 0.46), (1.5, 30, 60, 0.46), (1.5, 45, 10, 0.46),  # whole globe, then Europe
    (1.0, 45, 10, 1.0), (1.0, 48, 2, 2.0), (1.5, 41, 13, 2.0), (1.5, 38, 24, 2.0),
    (1.0, 38, 24, 4.0), (1.5, 31, 31, 4.0), (1.0, 30, 31, 8.0), (1.0, 25, 33, 8.0),  # Cairo, Nile
    (1.5, 30, 60, 1.0), (1.5, 28, 85, 1.0), (1.5, 28, 85, 4.0), (1.5, 30, 95, 4.0),  # Himalaya
    (1.5, 0, 180, 0.46), (1.5, -20, -70, 0.46), (1.5, -15, -70, 2.0), (1.5, -30, -70, 2.0),
    (1.5, 20, -20, 0.46), (1.5, 45, 10, 1.0), (1.0, 48, 2, 2.0),  # back to an earlier view
)


def frames(journey=JOURNEY):
    """Yield (settled, latitude, longitude, radius fraction): moving frames, then the settled one."""
    lat, lon, radius = journey[0][1:]
    for seconds, to_lat, to_lon, to_radius in journey:
        turn = (to_lon - lon + 180) % 360 - 180
        count = int(seconds * FPS)
        for i in range(1, count):
            t = i / count
            yield False, lat + t * (to_lat - lat), lon + t * turn, radius * (to_radius / radius) ** t
        lat, lon, radius = to_lat, to_lon, to_radius
        yield True, lat, lon, radius


def samples(lat, lon, fraction, width=WIDTH, height=HEIGHT, step=STEP):
    """Latitude and longitude under a grid of pixels, for a north-up orthographic view."""
    radius = fraction * min(width, height)
    s, c = math.sin(math.radians(lat)), math.cos(math.radians(lat))
    out = []
    for py in range(step // 2, height, step):
        y = (height / 2 - py) / radius
        for px in range(step // 2, width, step):
            x = (px - width / 2) / radius
            d = x * x + y * y
            if d < 1:
                z = math.sqrt(1 - d)
                out.append((math.degrees(math.asin(max(-1, min(1, y * c + z * s)))),
                            (lon + math.degrees(math.atan2(x, z * c - y * s)) + 180) % 360 - 180))
    return out


def level_for(fraction, height=HEIGHT):
    """The coarsest level whose cells are small enough at the middle of the view."""
    degree_px = fraction * height * math.radians(1)
    return next((n for n in LEVELS if degree_px / n <= MAX_CELL_PX), LEVELS[-1])


def tiles_for(points, level, tile):
    """Tiles as (level, row, column); the row-major file order is their sort order."""
    wide, high = 360 * level, 180 * level
    return [(level, min(high - 1, int((lat + 90) * level)) // tile,
             min(wide - 1, int((lon + 180) * level)) // tile) for lat, lon in points]


def morton(row, column):
    """File position that keeps nearby tiles together, by interleaving the two numbers' bits."""
    return sum(((column >> b & 1) << 2 * b) | ((row >> b & 1) << 2 * b + 1) for b in range(12))


def position(key, tile, order):
    level, row, column = key
    return morton(row, column) if order == "morton" else row * -(-360 * level // tile) + column


def seeks(missing, tile, order):
    """Runs of neighbouring file positions; each costs one access."""
    places = sorted((k[0], position(k, tile, order)) for k in missing)
    return sum(1 for i, p in enumerate(places) if i == 0 or p != (places[i - 1][0], places[i - 1][1] + 1))


def wait(missing, tile, order, drive, through=False):
    """Seconds to read and decode `missing`. `through` reads over a gap when that beats a seek."""
    if not missing:
        return 0.0
    rate, access = DRIVES[drive]
    one = tile * tile
    total = access + len(missing) * one * (STORED / rate + DECODE_NS * 1e-9)
    places = sorted((k[0], position(k, tile, order)) for k in missing)
    for (a_level, a), (b_level, b) in zip(places, places[1:]):
        if a_level != b_level:
            total += access
        elif b != a + 1:
            total += min(access, (b - a - 1) * one * STORED / rate) if through else access
    return total


class Cache:
    """Least recently used tiles within a byte budget. Tiles of the current view are never evicted."""

    def __init__(self, budget, tile):
        self.limit, self.held, self.over = budget // (tile * tile), OrderedDict(), 0

    def want(self, keys):
        keys = set(keys)
        missing = sorted(keys - self.held.keys())
        for k in sorted(keys):
            self.held[k] = True
            self.held.move_to_end(k)
        while len(self.held) > max(self.limit, len(keys)):
            self.held.popitem(last=False)
        self.over += len(keys) > self.limit
        return missing


def run(views, tile, budget, order="rows", while_moving=False):
    """`views` holds (settled, level, points). Returns counts for the whole journey."""
    cache = Cache(budget, tile)
    total = dict(reads=0, seeks=0, moving_seeks=0, over=0)
    waits, have, wanted = [], 0, 0
    for settled, level, points in views:
        keys = tiles_for(points, level, tile)
        if not settled:
            wanted += len(keys)
            have += sum(k in cache.held for k in keys)
        if settled or while_moving:
            missing = cache.want(keys)
            n = seeks(missing, tile, order)
            total["reads"] += len(missing)
            total["seeks"] += n
            total["moving_seeks"] += 0 if settled else n
            if settled:
                waits.append(missing)
    total["over"] = cache.over
    total["bytes"] = int(total["reads"] * tile * tile * STORED)
    total["shown_while_moving"] = round(have / wanted, 3) if wanted else None
    for name in DRIVES:
        for label, through in (("", False), ("_through", True)):
            times = sorted(wait(m, tile, order, name, through) for m in waits)
            total[f"median_{name}{label}"] = round(times[len(times) // 2], 2)
            total[f"worst_{name}{label}"] = round(times[-1], 2)
    return total


def whole_layers():
    """Reading each level once, from start to end."""
    out = {}
    for level in LEVELS:
        cells = 360 * 180 * level * level
        out[level] = {"cells": cells, "stored": int(cells * STORED)}
        for name, (rate, access) in DRIVES.items():
            out[level][name] = round(access + cells * (STORED / rate + DECODE_NS * 1e-9), 2)
    return out


def prepare(journey=JOURNEY):
    return [(settled, level_for(r), samples(lat, lon, r)) for settled, lat, lon, r in frames(journey)]


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--json")
    options = parser.parse_args()
    views = prepare()
    result = {"settled_views": sum(v[0] for v in views), "moving_frames": sum(not v[0] for v in views),
              "whole_layers": whole_layers(), "runs": []}
    for order in ("rows", "morton"):
        for tile in TILES:
            for budget in BUDGETS:
                result["runs"].append({"order": order, "tile": tile, "budget": budget,
                                       **run(views, tile, budget, order)})
    for tile in TILES:
        result["runs"].append({"order": "rows", "tile": tile, "budget": BUDGETS[1], "while_moving": True,
                               **run(views, tile, BUDGETS[1], while_moving=True)})
    text = json.dumps(result, indent=1)
    if options.json:
        with open(options.json, "w", encoding="utf-8") as out:
            out.write(text + "\n")
    print(text)


if __name__ == "__main__":
    main()
