#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""RESOLVE's biomes beside the four classes the map draws (#53). Writes no pack.

    biome_names.py Ecoregions2017.zip --report atlas/reports/biome-names.json

The shipped grid merges RESOLVE's 14 biomes into four classes for coloring. This builds the grid
of biomes the same way, checks that merging it gives the shipped grid exactly, and measures it.
Biome names are the source's own words, unchanged. RESOLVE Ecoregions 2017 is CC BY 4.0.
"""
import argparse
from collections import Counter
import importlib.util
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CLASSES = ['unknown', 'desert', 'forest', 'grass and shrub', 'tundra']


def module(path):
    spec = importlib.util.spec_from_file_location(Path(path).stem, ROOT / path)
    out = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(out)
    return out


def biome_grid(builder, source):
    """One biome number a cell, by the rule of build_landclasses.build: the smallest ECO_ID wins."""
    names = {}
    merged = builder.biome_class

    def keep(number, name):
        if merged(number, name) == builder.UNKNOWN:
            return builder.UNKNOWN
        if names.setdefault(number, name) != name:
            raise ValueError('a biome number with two names')
        return number

    builder.biome_class = keep  # records() then yields biome numbers in place of classes
    try:
        cells, owners = bytearray(360 * 180), {}
        for eco_id, number, parts in builder.records(source):
            for cell in builder.cell_centers(parts):
                if eco_id < owners.get(cell, 2**31):
                    owners[cell] = eco_id
                    cells[cell] = number
    finally:
        builder.biome_class = merged
    return cells, names


def study(source):
    builder = module('tools/landclass-builder/build_landclasses.py')
    codec = module('tools/grid-codec/grid_codec.py')
    cells, names = biome_grid(builder, source)
    to_class = {n: builder.biome_class(n, name) for n, name in names.items()}
    merged = bytes(to_class.get(c, builder.UNKNOWN) for c in cells)
    shipped = (ROOT / 'data/landclasses-1deg.ggrd').read_bytes()
    count = Counter(cells)
    return {'schema': 1, 'status': 'research; no pack or reader feature is approved',
            'merging_gives_the_shipped_grid': codec.encode_grid(360, 180, merged) == shipped,
            'grid_bytes': {'four_classes_shipped': len(shipped),
                           'fourteen_biomes': len(codec.encode_grid(360, 180, cells))},
            'name_bytes': sum(len(n.encode()) + 1 for n in names.values()),
            'cells_without_a_biome': count[0],
            'biomes': [{'number': n, 'name': names[n], 'drawn_as': CLASSES[to_class[n]],
                        'cells': count[n]} for n in sorted(names)]}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('source', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    args.report.write_text(json.dumps(study(args.source), indent=1, ensure_ascii=False) + '\n',
                           encoding='utf-8')
