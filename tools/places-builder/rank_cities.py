#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""Write data/city-classes.json: the zoom at which Natural Earth first shows each bundled city (#38).

    rank_cities.py ne_10m_populated_places.zip [--output data/city-classes.json]

build_places.py turns that zoom into the size class stored in the pack. The file holds only what the pinned
source says; no population, distance or judgement of ours decides a class. A city that cannot be matched with
confidence has no zoom and goes in the last class: it stays in the catalog and in Find, and appears at the
closest zoom.
"""
import argparse
import hashlib
import importlib.util
import json
import math
from pathlib import Path
import struct
import zipfile

ROOT = Path(__file__).resolve().parents[2]
SOURCE_SHA = 'cd149186f03d2603e0410da399b980a4357d0ac32d3a2305a49ed3dffcc41d7b'
LARGE = ROOT / 'data/wikidata-cities-large-20261102.json'
EARTH_KM = 6371.0088
SAME_ITEM_KM = 50  # Natural Earth gives Pyongyang's Wikidata item to a town 94 km away as well
SAME_NAME_KM = 30


def load(name):
    spec = importlib.util.spec_from_file_location(Path(name).stem, ROOT / 'tools' / name)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def km(a, b):
    """Great-circle distance between two (longitude, latitude) points in degrees."""
    (alon, alat), (blon, blat) = [map(math.radians, p) for p in (a, b)]
    h = (math.sin((blat - alat) / 2) ** 2 +
         math.cos(alat) * math.cos(blat) * math.sin((blon - alon) / 2) ** 2)
    return 2 * EARTH_KM * math.asin(min(1, math.sqrt(h)))


def fold(name):
    return ''.join(c for c in name.casefold() if c.isalnum())


def read_places(path):
    raw = Path(path).read_bytes()
    if hashlib.sha256(raw).hexdigest() != SOURCE_SHA:
        raise ValueError('source hash')
    with zipfile.ZipFile(path) as z:
        base = 'ne_10m_populated_places'
        rows = load('country-builder/build_countries.py').read_dbf(z.read(base + '.dbf'))
        shp = z.read(base + '.shp')
    if len(shp) != 100 + 28 * len(rows):
        raise ValueError('expected one point a record')
    places = []
    for i, row in enumerate(rows):
        _, words, kind, lon, lat = struct.unpack_from('>II', shp, 100 + 28 * i) + \
            struct.unpack_from('<Idd', shp, 108 + 28 * i)
        if words != 10 or kind != 1:
            raise ValueError('expected points')
        places.append({'item': row['WIKIDATAID'], 'names': (row['NAME'], row['NAME_EN']),
                       'zoom': float(row['MIN_ZOOM']), 'at': (lon, lat)})
    return places


def rank(cities, places):
    """One entry a city, by Q number. Two candidates are no match: nothing is guessed."""
    entries = []
    for qid, name, lon, lat in sorted(c[:4] for c in cities):
        near = [(p, km((lon, lat), p['at'])) for p in places
                if abs(p['at'][1] - lat) < 1]
        found = [p for p, d in near if p['item'] == f'Q{qid}' and d <= SAME_ITEM_KM]
        why = 'item'
        if not found:
            found = [p for p, d in near if d <= SAME_NAME_KM and fold(name) in map(fold, p['names'])]
            why = 'name'
        entry = {'item': f'Q{qid}', 'name': name, 'min_zoom': None, 'match': 'none'}
        if len(found) == 1:
            entry.update(min_zoom=found[0]['zoom'], match=why)
        elif found:
            entry['match'] = 'more than one'
        entries.append(entry)
    return entries


def check_taken_ranks(curation, places):
    """A city that takes another place's rank in city-curation.json takes what the source says."""
    for entry in curation.values():
        taken = entry.get('rank_as')
        if taken and [p['zoom'] for p in places if p['item'] == taken['item'] and
                      taken['name'] in p['names']] != [taken['min_zoom']]:
            raise ValueError(f"curation: {entry['item']}: rank_as does not match the source")


def document(entries):
    head = {'format': 'Poodle Earth city classes, version 1',
            'made_by': 'tools/places-builder/rank_cities.py. Generated: a reviewed exception does not belong here.',
            'source': {'dataset': 'Natural Earth 1:10m populated places 5.1.2', 'sha256': SOURCE_SHA},
            'fields': {'min_zoom': "Natural Earth's MIN_ZOOM: the zoom at which it first shows the place. null: no confident match.",
                       'match': f'item: same Wikidata item within {SAME_ITEM_KM} km. name: same name within {SAME_NAME_KM} km.'}}
    text = json.dumps(head, indent=2, ensure_ascii=False)[:-2]
    rows = ',\n'.join('    ' + json.dumps(e, ensure_ascii=False) for e in entries)
    return f'{text},\n  "cities": [\n{rows}\n  ]\n}}\n'


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('source')
    parser.add_argument('--output', type=Path, default=ROOT / 'data/city-classes.json')
    args = parser.parse_args()
    builder = load('places-builder/build_places.py')
    places = read_places(args.source)
    check_taken_ranks(builder.CURATION, places)
    args.output.write_text(document(rank(builder.bundled_cities(LARGE), places)), encoding='utf-8')
