#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""Say in words what changed on the map between two versions of the city and country packs.

    geographic_delta.py OLD [NEW] [--expect-none]

OLD and NEW are Git revisions; without NEW, the files in the working tree. Prints Markdown for a pull
request: cities added, removed, renamed, moved or given another size class, countries whose name or
outline changed, and the entries of data/city-curation.json that changed, with their reasons.

The country given for a city is the mapped outline that contains its point, found as the atlas finds it
for a click. It is not a statement of who governs the city, and it is not the country that a source
response or a curation entry gives.

--expect-none is for a change that should leave the map alone: exit status 1 if anything differs.
"""
import argparse
import json
import math
from pathlib import Path
import struct
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
CITIES, COUNTRIES = 'data/cities.gplc', 'data/countries.gpol'
CURATION = 'data/city-curation.json'
# What a class means to a reader: the widest view that marks the city (max_place_tier).
SIZES = ('whole globe', 'continent', 'region', 'closest view')


def read(revision, path):
    """The file's bytes, or None when that version has no such file."""
    if revision is None:
        file = ROOT / path
        return file.read_bytes() if file.is_file() else None
    done = subprocess.run(['git', '-C', str(ROOT), 'show', f'{revision}:{path}'], capture_output=True)
    if done.returncode == 0:
        return done.stdout
    subprocess.run(['git', '-C', str(ROOT), 'rev-parse', '--verify', '--quiet', revision + '^{commit}'],
                   check=True, capture_output=True)  # an unknown revision is an error, not "no file"
    return None


def cities(raw):
    """Q number -> (name, longitude, latitude, size class). A version 1 pack has no size classes."""
    magic, version, _, count, _ = struct.unpack_from('<4sHHII', raw)
    if magic != b'GPLC' or version not in (1, 2):
        raise ValueError('not a city pack')
    out, names = {}, 24 + 24 * count
    for i in range(count):
        q, lon, lat, at, size, tier = struct.unpack_from('<IiiIII', raw, 24 + 24 * i)
        out[q] = (raw[names + at:names + at + size].decode('ascii'), lon / 1e6, lat / 1e6,
                  tier if version == 2 else None)
    return out


def countries(raw):
    """[(name, [ring, ...])] in pack order. A ring is (hole, parent, points): the parent is counted from
    the country's own first ring, so that a change to one country does not alter the next, and a point is
    (longitude, latitude) in microdegrees."""
    magic, version, _, count, rings, points, _ = struct.unpack_from('<4sHHIIII', raw)
    if magic != b'GPOL' or version != 1:
        raise ValueError('not a country pack')
    ring_at = 32 + 16 * count
    point_at = ring_at + 16 * rings
    text = point_at + 8 * points
    out = []
    for i in range(count):
        first, number, at, size = struct.unpack_from('<IIII', raw, 32 + 16 * i)
        shape = []
        for r in range(first, first + number):
            start, length, hole, parent = struct.unpack_from('<IIII', raw, ring_at + 16 * r)
            shape.append((bool(hole), parent - first,
                          tuple(struct.iter_unpack('<ii', raw[point_at + 8 * start:
                                                              point_at + 8 * (start + length)]))))
        out.append((raw[text + at:text + at + size].decode('ascii'), shape))
    return out


def unit(lon, lat):
    """to_unit_vector (src/core/geometry.cpp), step for step: some borders have edges about a metre long,
    where a different last digit decides whether a corner is on its own boundary."""
    wrapped = math.fmod(lon + 180, 360)
    turn = ((wrapped + 360 if wrapped < 0 else wrapped) - 180) * (math.pi / 180)
    phi = lat * (math.pi / 180)
    return math.cos(phi) * math.sin(turn), math.sin(phi), math.cos(phi) * math.cos(turn)


def dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def contains(points, p):
    """Whether a ring holds the unit vector p, or has it on its boundary. This is CountryScene::contains
    (src/core/countries.cpp) with the same tolerances: edges are great-circle arcs, and the signed angle
    they turn through as seen from p is a full circle inside the ring. A flat longitude and latitude test
    is wrong for a ring that crosses 180 degrees or goes round a pole."""
    ring = [unit(lon / 1e6, lat / 1e6) for lon, lat in points]
    winding = 0.0
    for a, b in zip(ring[-1:] + ring, ring):
        normal = (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
        size = math.sqrt(dot(normal, normal))
        if size > 1e-14 and abs(dot(p, normal)) <= 1e-10 * size and \
                dot(p, (a[0] + b[0], a[1] + b[1], a[2] + b[2])) >= 1 + dot(a, b) - 1e-10:
            return True
        winding += math.atan2(dot(p, normal), dot(a, b) - dot(p, a) * dot(p, b))
    return winding > math.pi


def country_at(lon, lat, shapes):
    """The first country in pack order with an outline around the point and no hole of that outline there,
    as CountryScene::pick decides it. An outline includes its boundary; a hole takes its own away."""
    p = unit(lon, lat)
    for name, rings in shapes:
        for i, (hole, _, outer) in enumerate(rings):
            if not hole and contains(outer, p) and not any(
                    inner and parent == i and contains(points, p) for inner, parent, points in rings):
                return name
    return 'on no mapped country (coast, small state or sea)'


def km(a, b):
    lon, lat, lon2, lat2 = map(math.radians, (*a, *b))
    h = math.sin((lat2 - lat) / 2) ** 2 + \
        math.cos(lat) * math.cos(lat2) * math.sin((lon2 - lon) / 2) ** 2
    return 12742.0176 * math.asin(min(1, math.sqrt(h)))


def size_class(tier):
    return 'no size class' if tier is None else SIZES[tier]


def curation(raw):
    return {e['item']: e for e in json.loads(raw)['entries']} if raw else {}


def delta(old, new, old_countries, new_countries, old_entries, new_entries):
    """[(heading, [line, ...])] for everything that differs; empty when nothing does."""
    sections = []

    def section(title, lines):
        if lines:
            sections.append((f'{title} ({len(lines)})', lines))

    def why(q, entries):
        entry = entries.get(f'Q{q}')
        return f' {entry["reason"]} ({entry["review"]})' if entry else ' No curation entry: it follows ' \
            'from the source response or the selection rules.'

    def by_name(ids, pack):
        return sorted(ids, key=lambda q: (pack[q][0], q))

    def line(q, pack, shapes, entries):
        name, lon, lat, tier = pack[q]
        return f'**{name}** (Q{q}), {country_at(lon, lat, shapes)}, {size_class(tier)}.{why(q, entries)}'

    both = old.keys() & new.keys()
    section('Cities added', [line(q, new, new_countries, new_entries)
                             for q in by_name(new.keys() - old.keys(), new)])
    section('Cities removed', [line(q, old, old_countries, new_entries)
                               for q in by_name(old.keys() - new.keys(), old)])
    section('Cities renamed', [f'{old[q][0]} is now **{new[q][0]}** (Q{q}).{why(q, new_entries)}'
                               for q in by_name(both, new) if old[q][0] != new[q][0]])
    section('Cities moved', [f'**{new[q][0]}** (Q{q}) by {km(old[q][1:3], new[q][1:3]):.1f} km.'
                             for q in by_name(both, new) if old[q][1:3] != new[q][1:3]])
    section('Size class changed', [f'**{new[q][0]}** (Q{q}): {size_class(old[q][3])} to '
                                   f'{size_class(new[q][3])}.'
                                   for q in by_name(both, new) if old[q][3] != new[q][3]])

    # Country rows have no key, so an equal outline is what shows that a row is the same country.
    a, b = dict(old_countries), dict(new_countries)
    gone, came = [n for n in a if n not in b], [n for n in b if n not in a]
    renamed = [(n, m) for n in gone for m in came if a[n] == b[m]]
    section('Countries renamed', [f'{n} is now **{m}**.' for n, m in renamed])
    section('Countries added', [f'**{m}**.' for m in came if m not in {m for _, m in renamed}])
    section('Countries removed', [f'**{n}**.' for n in gone if n not in {n for n, _ in renamed}])
    section('Country outlines changed', [f'**{n}**.' for n in b if n in a and a[n] != b[n]])

    changed = []
    for item in sorted(old_entries.keys() | new_entries.keys(), key=lambda item: int(item[1:])):
        before, after = old_entries.get(item), new_entries.get(item)
        if before != after:
            entry = after or before
            changed.append(f'{entry["expect"]["label"]} ({item}): {entry["action"]}, '
                           f'{"new" if not before else "withdrawn" if not after else "edited"}. '
                           f'{entry["reason"]} ({entry["review"]})')
    section('Curation entries changed', changed)
    return sections


def on_the_map(title):
    """A curation entry that restates the map as it was changes the record, not the map."""
    return not title.startswith('Curation entries')


def report(old_name, new_name, old, new, sections):
    lines = [f'## Geographic changes, {old_name} to {new_name}', '']
    if any(on_the_map(title) for title, _ in sections):
        lines += [f'Cities: {len(old)} before, {len(new)} after. The country given for a city is the '
                  'mapped outline that contains its point, not a statement of who governs it.', '']
    else:
        lines += [f'None on the map: {len(new)} cities, and every name, position, size class and country '
                  'outline is the same.', '']
    for title, rows in sections:
        lines += [f'### {title}', ''] + [f'- {row}' for row in rows] + ['']
    return '\n'.join(lines)


def compare(old_revision, new_revision):
    old, new = (cities(read(r, CITIES)) for r in (old_revision, new_revision))
    shapes = [countries(read(r, COUNTRIES)) for r in (old_revision, new_revision)]
    entries = [curation(read(r, CURATION)) for r in (old_revision, new_revision)]
    return old, new, delta(old, new, *shapes, *entries)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('old')
    parser.add_argument('new', nargs='?')
    parser.add_argument('--expect-none', action='store_true')
    args = parser.parse_args()
    before, after, found = compare(args.old, args.new)
    print(report(args.old, args.new or 'the working tree', before, after, found), end='')
    sys.exit(args.expect_none and any(on_the_map(title) for title, _ in found))
