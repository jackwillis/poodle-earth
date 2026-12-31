#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""Choose main rivers from Natural Earth and check that they hold together (#53). Writes no pack.

    main_rivers.py CACHE --report atlas/reports/main-rivers.json [--lines SCRATCH_FOLDER]

CACHE holds the locked Natural Earth archives. Only the standard library is needed.

Selection: a river is taken whole. When any part of it has a SCALERANK up to the limit, every part
with the same Wikidata item (or, without one, the same name) in the same connected system comes too.
A system that then stops at a river not chosen, without reaching the sea, brings that river as well.
Canals are left out. Each part keeps its source class: river, or centre line through a lake.

Continuity: the source draws one river in many parts whose ends often miss each other by some
hundred metres. An end within JOIN_KM of another part counts as joined to it.
"""
import argparse
from collections import defaultdict
import json
import math
from pathlib import Path
import struct
import zlib

from sources import locked_sources, read_source

EARTH_KM = 6371.0088
JOIN_KM = 1.0   # one step of the atlas grid is 0.6 km at the equator
SHORE_KM = 5.0  # an open end this near the sea or a lake counts as reaching it
STEP = 360 / 65536
RANKS = (2, 3, 4, 5)
TOLERANCES = (0, .02, .05, .1)  # degrees
CLASSES = {'River': 'river', 'Lake Centerline': 'lake'}


def vector(point):
    lon, lat = map(math.radians, point[:2])
    return math.cos(lat) * math.cos(lon), math.cos(lat) * math.sin(lon), math.sin(lat)


def km(a, b):
    return 2 * EARTH_KM * math.asin(min(1, math.dist(a, b) / 2))


class Near:
    """Points in cubes of the unit sphere's space, to find those within a fixed distance."""

    def __init__(self, reach_km):
        self.reach = reach_km
        self.size = reach_km / EARTH_KM
        self.cubes = defaultdict(list)

    def cube(self, v):
        return tuple(math.floor(c / self.size) for c in v)

    def add(self, v, value):
        self.cubes[self.cube(v)].append((v, value))

    def find(self, v):
        x, y, z = self.cube(v)
        for i in (x - 1, x, x + 1):
            for j in (y - 1, y, y + 1):
                for k in (z - 1, z, z + 1):
                    for other, value in self.cubes.get((i, j, k), ()):
                        d = km(v, other)
                        if d <= self.reach:
                            yield d, value


def dense(line, step_km):
    """The line's points as vectors, with more between them so that none are farther apart."""
    out = [vector(line[0])]
    for a, b in zip(line, line[1:]):
        va, vb = vector(a), vector(b)
        n = max(1, math.ceil(km(va, vb) / step_km))
        for i in range(1, n + 1):
            p = [x + (y - x) * i / n for x, y in zip(va, vb)]
            length = math.hypot(*p)
            out.append(tuple(c / length for c in p))
    return out


class Groups:
    def __init__(self, count):
        self.parent = list(range(count))

    def top(self, i):
        while self.parent[i] != i:
            self.parent[i] = self.parent[self.parent[i]]
            i = self.parent[i]
        return i

    def join(self, a, b):
        a, b = sorted((self.top(a), self.top(b)))
        self.parent[b] = a


def river_parts(rows):
    """One dict a drawn part, canals left out."""
    parts = []
    for row, lines in rows:
        kind = CLASSES.get(row['FEATURECLA'])
        for line in lines if kind else ():
            if len(line) > 1:
                parts.append({'line': [p[:2] for p in line], 'class': kind,
                              'rank': float(row['SCALERANK']), 'item': row['WIKIDATAID'] or None,
                              'name': row['NAME'], 'name_en': row['NAME_EN'],
                              'source_id': row['NE_ID']})
    return parts


def joints(parts):
    """For each part's two ends, the other parts that come within JOIN_KM of it."""
    near = Near(JOIN_KM)
    for i, part in enumerate(parts):
        for v in dense(part['line'], JOIN_KM):
            near.add(v, i)
    return [[{j for _, j in near.find(vector(part['line'][end])) if j != i} for end in (0, -1)]
            for i, part in enumerate(parts)]


def systems(parts, touching, chosen):
    groups = Groups(len(parts))
    for i in chosen:
        for end in touching[i]:
            for j in end & chosen:
                groups.join(i, j)
    out = defaultdict(set)
    for i in chosen:
        out[groups.top(i)].add(i)
    return list(out.values())


def whole_rivers(parts, touching, limit, sea=None):
    """The choice at a rank limit. With `sea`, completed as described at the top."""
    everything = set(range(len(parts)))
    system = {i: n for n, group in enumerate(systems(parts, touching, everything)) for i in group}
    river = lambda i: (parts[i]['item'] or parts[i]['name'] or i, system[i])
    wanted = {river(i) for i in everything if parts[i]['rank'] <= limit}
    while True:
        chosen = {i for i in everything if river(i) in wanted}
        more = set()
        for group in systems(parts, touching, chosen) if sea else ():
            open_ends = [(i, side, others) for i in group for side, others in enumerate(touching[i])
                         if not others & group]
            if not any(any(sea.find(vector(parts[i]['line'][-side]))) for i, side, _ in open_ends):
                more |= {river(j) for _, _, others in open_ends for j in others}
        if more <= wanted:
            return chosen
        wanted |= more


def ends(parts, touching, group, sea, lakes):
    """What a connected system runs into. The source gives no direction of flow, so any open end counts."""
    found = {'sea': [], 'lake': [], 'river not chosen': [], 'nothing': []}
    for i in sorted(group):
        for side, others in enumerate(touching[i]):
            if others & group:
                continue
            point = parts[i]['line'][-side]
            v = vector(point)
            kind = ('sea' if any(sea.find(v)) else 'river not chosen' if others else
                    'lake' if any(lakes.find(v)) else 'nothing')
            found[kind].append([round(c, 2) for c in point])
    return found


def meeting_points(parts, touching):
    """For each part, its points where the end of another part meets it. Simplifying must keep them."""
    keep = [set() for _ in parts]
    vectors = [[vector(p) for p in part['line']] for part in parts]
    for i, both in enumerate(touching):
        for side, others in enumerate(both):
            v = vectors[i][-side]
            for j in others:
                keep[j].add(min(range(len(vectors[j])), key=lambda n: math.dist(v, vectors[j][n])))
    return keep


def simplify(line, tolerance, fixed=()):
    """Douglas-Peucker in degrees, longitude scaled by the latitude. Both ends and `fixed` stay."""
    if not tolerance or len(line) < 3:
        return line
    stops = sorted({0, len(line) - 1, *fixed})
    keep, work = set(stops), list(zip(stops, stops[1:]))
    while work:
        a, b = work.pop()
        shrink = math.cos(math.radians((line[a][1] + line[b][1]) / 2))
        flat = lambda p: (p[0] * shrink, p[1])
        (ax, ay), (bx, by) = flat(line[a]), flat(line[b])
        length = (bx - ax) ** 2 + (by - ay) ** 2
        worst, at = tolerance, None
        for i in range(a + 1, b):
            x, y = flat(line[i])
            t = max(0, min(1, ((x - ax) * (bx - ax) + (y - ay) * (by - ay)) / length)) if length else 0
            d = math.hypot(x - ax - t * (bx - ax), y - ay - t * (by - ay))
            if d > worst:
                worst, at = d, i
        if at is not None:
            keep.add(at)
            work += [(a, at), (at, b)]
    return [line[i] for i in sorted(keep)]


def quantize(line):
    out = []
    for lon, lat in line:
        q = (math.floor((lon + 180) / STEP + .5) % 65536,
             min(32768, max(0, math.floor((lat + 90) / STEP + .5))))
        if not out or out[-1] != q:
            out.append(q)
    return out if len(out) > 1 else None


def varint(value):
    value = value * 2 if value >= 0 else -value * 2 - 1
    out = bytearray()
    while value > 127:
        out.append(value & 127 | 128)
        value >>= 7
    out.append(value)
    return bytes(out)


def encodings(lines):
    """Bytes of the same quantized lines in each layout tried, headers and credit text left out."""
    points = sum(map(len, lines))
    fixed = b''.join(struct.pack('<HH', *p) for line in lines for p in line)
    delta = bytearray()
    for line in lines:
        delta += struct.pack('<HH', *line[0])
        for a, b in zip(line, line[1:]):
            delta += varint((b[0] - a[0] + 32768) % 65536 - 32768) + varint(b[1] - a[1])
    table = 4 * len(lines)
    return {'lines': len(lines), 'points': points, 'as_gatl': table + len(fixed),
            'as_gatl_deflated': table + len(zlib.compress(fixed, 9)), 'as_deltas': table + len(delta)}


def inside(lon, lat, rings):
    odd = False
    for ring in rings:
        for (ax, ay), (bx, by) in zip(ring, ring[1:]):
            if (ay > lat) != (by > lat) and lon < ax + (lat - ay) * (bx - ax) / (by - ay):
                odd = not odd
    return odd


def features(parts, chosen):
    """Named rivers in the choice: one a (Wikidata item or name). A list for review, not identities."""
    out = defaultdict(set)
    for i in chosen:
        out[parts[i]['item'] or parts[i]['name'] or None].add(i)
    return out


def shore(rows, reach):
    near = Near(reach)
    for _, lines in rows:
        for line in lines:
            for v in dense(line, reach / 2):
                near.add(v, True)
    return near


def study(cache):
    layer = {s['id']: s for s in locked_sources()}
    read = lambda name: read_source(layer[name], cache)[1]
    rows = read('ne_50m_rivers_lake_centerlines')
    parts = river_parts(rows)
    touching = joints(parts)
    sea, lakes = shore(read('ne_50m_coastline'), SHORE_KM), shore(read('ne_50m_lakes'), SHORE_KM)
    coarse_sea = shore(read('ne_110m_coastline'), 100)
    coarse_land = [[[p[:2] for p in ring] for ring in rings]
                   for _, rings in read('ne_110m_admin_0_countries')]
    fixed = meeting_points(parts, touching)
    fine = {(low.get('wikidataid') or '') for row, lines in read('ne_10m_rivers_lake_centerlines') if lines
            for low in [{k.lower(): v for k, v in row.items()}]} - {''}
    choices, picks = {}, {}
    for limit in RANKS:
        by_rank = {i for i, p in enumerate(parts) if p['rank'] <= limit}
        chosen = whole_rivers(parts, touching, limit, sea)
        picks[limit] = chosen
        rivers = {i for i in chosen if parts[i]['class'] == 'river'}
        groups = systems(parts, touching, chosen)
        named = features(parts, chosen)
        open_ends, mouths = [], []
        reach = {'sea': 0, 'lake': 0, 'river not chosen': 0, 'nothing': 0}
        for group in groups:
            found = ends(parts, touching, group, sea, lakes)
            kind = next(k for k in reach if found[k]) if any(found.values()) else 'nothing'
            reach[kind] += 1
            mouths += found['sea']
            if kind != 'sea':
                open_ends.append({'names': sorted({parts[i]['name_en'] or parts[i]['name'] or '(no name)'
                                                   for i in group}), 'reaches': kind, 'ends': found})
        gaps = [min((d for d, _ in coarse_sea.find(vector(m))), default=100) for m in mouths]
        dry = [any(inside(*m, rings) for rings in coarse_land) for m in mouths]
        in_groups = lambda ids, groups: sum(bool(ids & g) for g in groups)
        choices[str(limit)] = {
            'parts': len(chosen), 'parts_by_rank_alone': len(by_rank),
            'rivers_added_to_complete_a_system': sorted(
                {parts[i]['name_en'] or parts[i]['name'] or '(no name)'
                 for i in chosen - whole_rivers(parts, touching, limit)}),
            'lake_parts': len(chosen) - len(rivers),
            'connected_systems': len(groups),
            'connected_systems_by_rank_alone': len(systems(parts, touching, by_rank)),
            'connected_systems_without_lake_lines': len(systems(parts, touching, rivers)),
            'systems_reaching': reach,
            'named_rivers': sum(k is not None for k in named),
            'rivers_with_a_wikidata_item': sum(parts[min(ids)]['item'] is not None for ids in named.values()),
            'of_those_also_in_the_10m_source': sum(parts[min(ids)]['item'] in fine for ids in named.values()),
            'rivers_in_more_than_one_piece': sorted(
                f'{parts[min(ids)]["name_en"] or parts[min(ids)]["name"]}: {in_groups(ids, groups)}'
                for key, ids in named.items() if key is not None and in_groups(ids, groups) > 1),
            'mouths': len(mouths),
            'mouths_over_10_km_from_the_110m_coast': sum(g > 10 for g in gaps),
            'mouths_over_50_km_from_the_110m_coast': sum(g > 50 for g in gaps),
            'mouths_that_stop_on_land_over_10_km_short': sum(g > 10 and d for g, d in zip(gaps, dry)),
            'mouths_that_end_in_the_sea_over_10_km_out': sum(g > 10 and not d for g, d in zip(gaps, dry)),
            'name_bytes': sum(len((parts[min(ids)]['name_en'] or '').encode()) + 1
                              for key, ids in named.items() if key is not None),
            'encodings': {str(t): encodings([q for i in sorted(chosen)
                                             if (q := quantize(simplify(parts[i]['line'], t, fixed[i])))])
                          for t in TOLERANCES},
            'rivers': sorted(parts[min(ids)]['name_en'] or parts[min(ids)]['name']
                             for key, ids in named.items() if key is not None),
            'systems_not_reaching_the_sea': sorted(open_ends, key=lambda g: (g['reaches'], g['names']))}
    return parts, picks, {
        'schema': 1, 'status': 'research; no river is approved and no format is adopted',
        'source': {k: layer['ne_50m_rivers_lake_centerlines'][k] for k in ('id', 'sha256')},
        'join_km': JOIN_KM, 'shore_km': SHORE_KM,
        'source_records': len(rows), 'canal_records_left_out': sum(r['FEATURECLA'] == 'Canal' for r, _ in rows),
        'choices': choices}, fixed


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('cache', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    parser.add_argument('--tolerance', type=float, default=.05, help='for --lines, in degrees')
    parser.add_argument('--lines', type=Path, help='scratch folder for the chosen lines, as JSON')
    args = parser.parse_args()
    parts, picks, result, fixed = study(args.cache)
    args.report.write_text(json.dumps(result, indent=1, ensure_ascii=False) + '\n', encoding='utf-8')
    if args.lines:
        args.lines.mkdir(parents=True, exist_ok=True)
        for limit, chosen in picks.items():
            (args.lines / f'rank-{limit}.json').write_text(
                json.dumps([{**parts[i], 'line': simplify(parts[i]['line'], args.tolerance, fixed[i])}
                            for i in sorted(chosen)], ensure_ascii=False), encoding='utf-8')
