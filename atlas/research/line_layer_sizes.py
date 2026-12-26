#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""Measure finer coastlines, borders and rivers in the shipped GATL line format. Writes no pack.

    line_layer_sizes.py CACHE

Uses the production quantizer and encoder. GATL has no river layer number, so rivers are counted under
the border number: the size is right, the file is not one a reader should load.
"""
import argparse
import importlib.util
import json
from pathlib import Path

from audit import number
from sources import ATLAS, locked_sources, read_source

spec = importlib.util.spec_from_file_location(
    'gatl', ATLAS.parent / 'tools/atlas-builder/build_atlas.py')
gatl = importlib.util.module_from_spec(spec)
spec.loader.exec_module(gatl)


def measure(rows):
    lines = []
    for parts in rows:
        for part in parts:
            line = gatl.quantized_polyline([(max(-180, min(180, x)), y) for x, y in part])
            if line:
                lines.append(line)
    size = len(gatl.encode([(gatl.LAYER_BORDER, lines)], '')) if lines else 0
    return {'lines': len(lines), 'points': sum(map(len, lines)), 'gatl_bytes': size}


def sizes(cache):
    layer = {s['id']: s for s in locked_sources()}
    read = lambda name: read_source(layer[name], cache)[1]
    out = {}
    for scale in ('110m', '50m', '10m'):
        for name in ('coastline', 'admin_0_boundary_lines_land'):
            out['%s %s' % (scale, name)] = measure(p for _, p in read('ne_%s_%s' % (scale, name)))
    for scale, rank in (('50m', 2), ('50m', 5), ('10m', 99)):
        rows = read('ne_%s_rivers_lake_centerlines' % scale)
        out['%s rivers, rank %d or less' % (scale, rank)] = measure(
            p for r, p in rows if number(r, 'SCALERANK', 99) <= rank)
    return out


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('cache', type=Path)
    print(json.dumps(sizes(parser.parse_args().cache), indent=1))
