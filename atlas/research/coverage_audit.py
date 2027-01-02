#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""Measure what the shipped atlas covers, against pinned Natural Earth layers. Changes no pack.

    coverage_audit.py CACHE [--report FILE]

CACHE holds the locked Natural Earth archives (sources.py). Places are joined by Wikidata ID. Where
that fails, a shipped city within 30 km under the same name counts as covered and is listed, because
the two sources then disagree about the item. Natural Earth is a second opinion here, not the truth:
its capital flags are unreviewed (#151) and its populations mix dates and mostly describe
metropolitan areas.
"""
import argparse
from collections import Counter, defaultdict
import json
import math
from pathlib import Path
import struct

from sources import locked_sources, read_source

ROOT = Path(__file__).resolve().parents[2]
LARGE = 'data/wikidata-cities-large-20261102.json'
RESPONSES = (LARGE, 'data/wikidata-cities-include-20261206.json',
             'data/wikidata-cities-reviewed-20261225.json',
             'data/wikidata-capitals-20270102.json')
EARTH_KM = 6371.0088
SAME_PLACE_KM = 30


def cities(raw):
    """The rows of a GPLC v2 pack: Q number, name, longitude, latitude, tier."""
    magic, version, _, count, text = struct.unpack_from('<4sHHII', raw)
    if magic != b'GPLC' or version != 2 or len(raw) != 24 + 24 * count + text:
        raise ValueError('expected a GPLC v2 pack')
    names, rows = 24 + 24 * count, []
    for i in range(count):
        q, lon, lat, at, size, tier = struct.unpack_from('<IiiIII', raw, 24 + 24 * i)
        rows.append({'q': q, 'name': raw[names + at:names + at + size].decode('ascii'),
                     'lon': lon / 1e6, 'lat': lat / 1e6, 'tier': tier})
    return rows


def qid(uri):
    return int(uri.rsplit('/Q', 1)[1])


def response_rows():
    """Q number -> the largest population and the country in the retained responses."""
    out = {}
    for name in RESPONSES:
        for b in json.loads((ROOT / name).read_bytes())['results']['bindings']:
            q, population = qid(b['item']['value']), float(b['pop']['value'])
            if q not in out or population > out[q]['population']:
                out[q] = {'population': population,
                          'country': qid(b['country']['value']) if 'country' in b else None}
    return out


def vector(lon, lat):
    lon, lat = math.radians(lon), math.radians(lat)
    return math.cos(lat) * math.cos(lon), math.cos(lat) * math.sin(lon), math.sin(lat)


def km(a, b):
    return EARTH_KM * math.acos(max(-1.0, min(1.0, sum(x * y for x, y in zip(a, b)))))


def fold(name):
    return ''.join(c for c in name.casefold() if c.isalnum())


def inside(lon, lat, rings):
    """Even-odd over all rings of one record, so holes work. Longitude is planar, as in the source."""
    hit = False
    for ring in rings:
        for (ax, ay), (bx, by) in zip(ring, ring[1:]):
            if (ay > lat) != (by > lat) and lon < ax + (bx - ax) * (lat - ay) / (by - ay):
                hit = not hit
    return hit


class Countries:
    def __init__(self, records):
        self.rows = [row for row, _ in records]
        self.shapes = []
        for _, parts in records:
            xs = [x for part in parts for x, _ in part]
            ys = [y for part in parts for _, y in part]
            self.shapes.append((min(xs), max(xs), min(ys), max(ys), parts))

    def at(self, lon, lat):
        for i, (west, east, south, north, parts) in enumerate(self.shapes):
            if west <= lon <= east and south <= lat <= north and inside(lon, lat, parts):
                return i
        return None


def sphere(count):
    """Evenly spread points (a Fibonacci lattice): each stands for the same area."""
    turn = math.pi * (3 - math.sqrt(5))
    for i in range(count):
        yield (math.degrees(i * turn) % 360 - 180,
               math.degrees(math.asin(1 - (2 * i + 1) / count)))


def quantile(values, share):
    return sorted(values)[min(len(values) - 1, int(share * len(values)))]


def land_points(countries, samples):
    out = []
    for lon, lat in sphere(samples):
        i = countries.at(lon, lat)
        if i is not None and countries.rows[i]['ADM0_A3'] != 'ATA':
            out.append((i, lon, lat, vector(lon, lat)))
    return out


def land_distance(land, vectors):
    """For each land sample, kilometres to the nearest of `vectors`."""
    return [km(v, max(vectors, key=lambda w: v[0] * w[0] + v[1] * w[1] + v[2] * w[2]))
            for _, _, _, v in land]


def distance_summary(values):
    return {'median_km': round(quantile(values, .5)), 'p90_km': round(quantile(values, .9)),
            'max_km': round(max(values)),
            'share_within_500_km': round(sum(d <= 500 for d in values) / len(values), 3)}


def cause(place_q, population, returned):
    if place_q in returned:
        return 'over the limit of 30 per country'
    return ('not in the Wikidata response; Natural Earth has 1,000,000 or more'
            if population >= 1000000 else
            'not in the Wikidata response; Natural Earth has under 1,000,000')


def load(cache):
    """(shipped cities, retained responses, 110m countries, 10m country rows, Natural Earth places).
    Each place carries the shipped city it matches, or None; the last value lists matches by name."""
    layer = {s['id']: s for s in locked_sources()}
    def read(name):
        return read_source(layer[name], cache)[1]
    pack = cities((ROOT / 'data/cities.gplc').read_bytes())
    returned = response_rows()
    countries = Countries(read('ne_110m_admin_0_countries'))
    fine = {row['ADM0_A3']: row for row, _ in read('ne_10m_admin_0_countries')}
    places = []
    for row, parts in read('ne_10m_populated_places'):
        lon, lat = parts[0][0]
        q = row['WIKIDATAID']
        places.append({'q': int(q[1:]) if q[1:].isdigit() else None, 'name': row['NAME'],
                       'name_en': row['NAME_EN'], 'country': row['ADM0_A3'],
                       'capital': float(row['ADM0CAP'] or 0) == 1, 'zoom': float(row['MIN_ZOOM']),
                       'population': float(row['POP_MAX'] or 0), 'lon': lon, 'lat': lat,
                       'v': vector(lon, lat)})
    for c in pack:
        c['v'] = vector(c['lon'], c['lat'])
        c['population'] = returned[c['q']]['population']
        c['wikidata_country'] = returned[c['q']]['country']
    shipped = {c['q']: c for c in pack}

    # Match each Natural Earth place to a shipped city.
    by_name = []
    for p in places:
        p['city'] = shipped.get(p['q'])
        if p['city'] is None:
            near = [c for c in pack if km(c['v'], p['v']) <= SAME_PLACE_KM and
                    fold(c['name']) in (fold(p['name']), fold(p['name_en']))]
            if near:
                p['city'] = near[0]
                by_name.append({'name': near[0]['name'], 'shipped': 'Q%d' % near[0]['q'],
                                'natural_earth': 'Q%d' % p['q'] if p['q'] else None})
    return pack, returned, countries, fine, places, by_name


def audit(cache, samples=40000):
    pack, returned, countries, fine, places, by_name = load(cache)
    shipped = {c['q']: c for c in pack}
    mapped = {row['ADM0_A3'] for row in countries.rows}
    by_country = defaultdict(list)
    for c in pack:
        by_country[c['wikidata_country']].append(c)
    country_rows = []
    for row in countries.rows:
        q = row['WIKIDATAID']
        own = by_country.get(int(q[1:]) if q[1:].isdigit() else None, [])
        country_rows.append({'code': row['ADM0_A3'], 'name': row['ADMIN'],
                             'population': int(float(row['POP_EST'])), 'cities': len(own)})
    empty = sorted((r for r in country_rows if not r['cities']),
                   key=lambda r: (-r['population'], r['code']))

    def missing(rows):
        return [{'name': p['name'], 'country': p['country'], 'min_zoom': p['zoom'],
                 'natural_earth_population': int(p['population']),
                 'cause': cause(p['q'], p['population'], returned)}
                for p in sorted(rows, key=lambda p: (p['zoom'], -p['population'], p['name']))
                if p['city'] is None]
    capitals = [p for p in places if p['capital'] and p['country'] in mapped]
    major = [p for p in places if p['zoom'] <= 3 and p['country'] in mapped]

    land = land_points(countries, samples)
    distances = land_distance(land, [c['v'] for c in pack])
    remote = {}
    for (i, lon, lat, _), d in zip(land, distances):
        if d > remote.get(i, (0,))[0]:
            remote[i] = (d, lon, lat)
    gaps = [{'country': countries.rows[i]['ADMIN'], 'km': round(d), 'near': [round(lon), round(lat)]}
            for i, (d, lon, lat) in sorted(remote.items(), key=lambda kv: -kv[1][0])[:12]]

    # What two obvious additions would do. Natural Earth supplies the points; nothing is proposed as data.
    empty_codes = {r['code'] for r in empty}
    first_capital = {}
    for p in sorted(capitals, key=lambda p: (p['zoom'], -p['population'], p['name'])):
        if p['country'] in empty_codes:
            first_capital.setdefault(p['country'], p)
    first_capital = list(first_capital.values())
    unshipped = [p for p in major if p['city'] is None and p['country'] != 'ATA']
    both = first_capital + [p for p in unshipped if p not in first_capital]
    scenarios = {name: {'added': len(extra), 'under_1000000': sum(p['population'] < 1e6 for p in extra),
                        **distance_summary(land_distance(land, [c['v'] for c in pack + extra]))}
                 for name, extra in (('a capital for each country without a city', first_capital),
                                     ('missing major places', unshipped), ('both', both))}

    pairs = sorted((round(km(a['v'], b['v']), 1), a['name'], b['name'])
                   for n, a in enumerate(pack) for b in pack[n + 1:] if km(a['v'], b['v']) <= 60)
    folded = Counter(fold(c['name']) for c in pack)
    located = [(c, countries.at(c['lon'], c['lat'])) for c in pack]
    moved = sorted(((round(km(p['city']['v'], p['v'])), p['city']['name']) for p in places
                    if p['q'] in shipped and km(p['city']['v'], p['v']) > 25), reverse=True)
    renamed = sorted((c['name'], p['name_en']) for p in places if (c := shipped.get(p['q']))
                     and fold(c['name']) not in (fold(p['name']), fold(p['name_en'])))
    absent = [r for code, r in fine.items() if code not in mapped]
    mapped_items = {row['WIKIDATAID'] for row in countries.rows}
    by_cause = lambda rows: dict(sorted(Counter(r['cause'] for r in rows).items()))
    capital_gaps, major_gaps = missing(capitals), missing(major)
    return {
        'schema': 1,
        'basis': 'Shipped packs against locked Natural Earth layers. Capital flags and populations '
                 'are Natural Earth source values, unreviewed.',
        'cities': {'count': len(pack), 'tiers': [sum(c['tier'] == t for c in pack) for t in range(4)],
                   'countries_with_a_city': sum(r['cities'] > 0 for r in country_rows),
                   'countries_without_a_city': len(empty),
                   'most': [[r['name'], r['cities']] for r in
                            sorted(country_rows, key=lambda r: (-r['cities'], r['code']))[:8]],
                   'largest_countries_without': [[r['name'], r['population']] for r in empty[:20]]},
        'capitals': {'flagged_on_the_map': len(capitals),
                     'shipped': len(capitals) - len(capital_gaps),
                     'missing_by_cause': by_cause(capital_gaps), 'missing': capital_gaps},
        'major_places': {'basis': 'Natural Earth MIN_ZOOM 3 or less', 'count': len(major),
                         'shipped': len(major) - len(major_gaps),
                         'missing_by_cause': by_cause(major_gaps), 'missing': major_gaps},
        'land_distance_to_a_city': {'basis': 'equal-area samples of the 110m land, no Antarctica',
                                    'samples': len(land), **distance_summary(distances),
                                    'widest_gaps': gaps},
        'scenarios': scenarios,
        'clusters': {'pairs_within_60_km': len(pairs), 'closest': pairs[:15]},
        'identity': {'repeated_names': sorted(c['name'] for c in pack if folded[fold(c['name'])] > 1),
                     'same_place_other_item': sorted(by_name, key=lambda r: r['name']),
                     'over_25_km_from_natural_earth': moved, 'names_that_differ': renamed},
        'cities_of_countries_not_on_the_map': sorted(
            c['name'] for c in pack if 'Q%s' % c['wikidata_country'] not in mapped_items),
        'cities_off_the_coarse_land': sorted(c['name'] for c, i in located if i is None),
        'countries_absent': {
            'count': len(absent),
            'by_type': dict(sorted(Counter(r['TYPE'] for r in absent).items())),
            'sovereign_by_population': [[r['ADMIN'], int(float(r['POP_EST']))] for r in
                                        sorted(absent, key=lambda r: -float(r['POP_EST']))
                                        if r['TYPE'] == 'Sovereign country']},
    }


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('cache', type=Path)
    parser.add_argument('--report', type=Path)
    args = parser.parse_args()
    text = json.dumps(audit(args.cache), indent=1, ensure_ascii=False) + '\n'
    if args.report:
        args.report.write_text(text, encoding='utf-8')
    else:
        print(text, end='')
