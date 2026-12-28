#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""Write an EXPERIMENTAL river file for `poodle-earth --rivers` (#31, #53). Not an adopted format.

    river_file.py CACHE OUTPUT --rank 4 [--tolerance 0.05]

The rivers and rules are those of main_rivers.py. The layout is that of docs/atlas-format.md with
version 0x8001 and two layers of its own: 3 for a river, 4 for a line through a lake. The high bit of
the version marks an experiment, so no later format can be mistaken for it. Lines of one river stand
next to each other. The file is a local experiment: do not commit or ship it.
"""
import argparse
from pathlib import Path
import struct
import zlib

import main_rivers as rivers
from sources import locked_sources, read_source

VERSION = 0x8001
LAYERS = {'river': 3, 'lake': 4}
SOURCE = 'ne_50m_rivers_lake_centerlines'


def encode(lines, text):
    """lines: (class, quantized points) in file order."""
    raw = text.encode('utf-8')
    if not lines or len(lines) > 65536 or len(raw) > 4096 or '\0' in text:
        raise ValueError('river file: too many or no lines, or bad text')
    if any(not 2 <= len(points) <= 65535 for _, points in lines):
        raise ValueError('river file: a line needs 2 to 65535 points')
    count = sum(len(points) for _, points in lines)
    if count > 1000000:
        raise ValueError('river file: too many points')
    body = b''.join(struct.pack('<BBH', LAYERS[kind], 0, len(points)) for kind, points in lines)
    body += b''.join(struct.pack('<HH', *p) for _, points in lines for p in points) + raw
    return struct.pack('<4sHHIIII', b'GATL', VERSION, 0, len(lines), count, len(raw), zlib.crc32(body)) + body


def choose(cache, rank, tolerance):
    layer = {s['id']: s for s in locked_sources()}
    read = lambda name: read_source(layer[name], cache)[1]
    parts = rivers.river_parts(read(SOURCE))
    touching = rivers.joints(parts)
    sea = rivers.shore(read('ne_50m_coastline'), rivers.SHORE_KM)
    fixed = rivers.meeting_points(parts, touching)
    chosen = rivers.whole_rivers(parts, touching, rank, sea)
    order = sorted(chosen, key=lambda i: (str(parts[i]['item'] or parts[i]['name'] or ''), i))
    lines = [(parts[i]['class'], q) for i in order
             if (q := rivers.quantize(rivers.simplify(parts[i]['line'], tolerance, fixed[i])))]
    text = (f'EXPERIMENT, not an adopted format. Rivers of rank {rank} or better, whole rivers and complete '
            f'systems, simplified to {tolerance:g} degrees. Source: Natural Earth 1:50m rivers and lake '
            f'centerlines, public domain, SHA-256 {layer[SOURCE]["sha256"]}.\n')
    return lines, text


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('cache', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--rank', type=int, choices=rivers.RANKS, required=True)
    parser.add_argument('--tolerance', type=float, default=.05, help='in degrees')
    args = parser.parse_args()
    lines, text = choose(args.cache, args.rank, args.tolerance)
    data = encode(lines, text)
    args.output.write_bytes(data)
    print(f'{args.output}: {len(data)} bytes, {len(lines)} lines, {sum(len(p) for _, p in lines)} points')
