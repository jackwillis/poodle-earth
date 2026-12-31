#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""Compare ways of ranking the shipped cities by importance (#38, #153). Changes no pack.

    selection_policies.py CACHE [--report FILE] [--packs DIR]

Every policy orders the same 323 cities; none removes one from the catalog. The first 31, 78 and 127
of each order are compared, the sizes that tiers 0, 0-1 and 0-2 have today, so that no policy wins by
showing more. --packs writes scratch GPLC files for pictures: only the first 78 cities of a policy,
with the first 31 in tier 0. They are for looking at, not for shipping.
"""
import argparse
from collections import Counter
import importlib.util
import json
from pathlib import Path

from coverage_audit import (ROOT, distance_summary, km, land_distance, land_points, load)

SIZES = (31, 78, 127)
SPACING_KM = 1000


def by_population(cities, population):
    """Today's rule: at the three sizes compared, exactly tiers 0, 0-1 and 0-2."""
    return sorted(cities, key=lambda c: (-population(c), c['q']))


def by_isolation(cities, population):
    """Distance to the nearest city with a larger population, farthest first."""
    order = by_population(cities, population)
    apart = {order[0]['q']: float('inf')}
    for i, c in enumerate(order[1:], 1):
        apart[c['q']] = min(km(c['v'], other['v']) for other in order[:i])
    return sorted(order, key=lambda c: (-apart[c['q']], c['q']))


def by_spaced_population(cities, population, weight=lambda c: 1):
    """Take the city with the most population, reduced in proportion when one already taken is
    nearer than SPACING_KM; repeat. The nearest-selected rule of the #91 study, over the globe."""
    left = by_population(cities, population)
    near = {c['q']: float('inf') for c in left}
    order = []
    while left:
        best = max(left, key=lambda c: (population(c) * weight(c) * min(1, near[c['q']] / SPACING_KM),
                                        -c['q']))
        left.remove(best)
        order.append(best)
        for c in left:
            near[c['q']] = min(near[c['q']], km(c['v'], best['v']))
    return order


def by_natural_earth(cities, population):
    """Natural Earth's MIN_ZOOM, a cartographer's ranking; shipped cities it lacks go last."""
    return sorted(cities, key=lambda c: (c['ne_zoom'], -population(c), c['q']))


POLICIES = {
    'population (today)': by_population,
    'isolation': by_isolation,
    'spaced population': by_spaced_population,
    'spaced, capitals doubled': lambda cities, population: by_spaced_population(
        cities, population, lambda c: 2 if c['ne_capital'] else 1),
    'Natural Earth zoom': by_natural_earth,
}


def measure(chosen, land):
    pairs = [km(a['v'], b['v']) for i, a in enumerate(chosen) for b in chosen[i + 1:]]
    countries = Counter(c['wikidata_country'] for c in chosen)
    summary = distance_summary(land_distance(land, [c['v'] for c in chosen]))
    return {'countries': len(countries), 'from_one_country': max(countries.values()),
            'pairs_within_300_km': sum(d < 300 for d in pairs),
            'land_median_km': summary['median_km'], 'land_p90_km': summary['p90_km'],
            'ne_major': sum(c['ne_zoom'] <= 3 for c in chosen)}


def compare(cache, samples=10000):
    pack, _, countries, _, places, _ = load(cache)
    for c in pack:
        c.update(ne_zoom=99.0, ne_capital=False, ne_population=0.0)
    for p in places:
        c = p['city']
        if c is not None and p['zoom'] < c['ne_zoom']:
            c.update(ne_zoom=p['zoom'], ne_capital=p['capital'], ne_population=p['population'])
    land = land_points(countries, samples)
    wikidata = lambda c: c['population']
    metro = lambda c: c['ne_population'] or c['population']
    orders, rows = {}, {}
    for name, policy in POLICIES.items():
        orders[name] = policy(pack, wikidata)
        other = policy(pack, metro)
        rows[name] = {str(n): {**measure(orders[name][:n], land),
                               # How many places the list keeps when the population source changes.
                               'kept_with_other_populations':
                                   len({c['q'] for c in orders[name][:n]} & {c['q'] for c in other[:n]}),
                               'names': [c['name'] for c in orders[name][:n]] if n == SIZES[0] else None}
                      for n in SIZES}
        for row in rows[name].values():
            if row['names'] is None:
                del row['names']
    return orders, {
        'schema': 1, 'spacing_km': SPACING_KM, 'land_samples': len(land),
        'cities_without_a_natural_earth_match': sum(c['ne_zoom'] == 99 for c in pack),
        'shipped_ne_major': sum(c['ne_zoom'] <= 3 for c in pack),
        'populations': 'Wikidata as shipped; the other set is Natural Earth POP_MAX where matched',
        'policies': rows}


def write_packs(orders, folder):
    spec = importlib.util.spec_from_file_location('places', ROOT / 'tools/places-builder/build_places.py')
    builder = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(builder)
    folder.mkdir(parents=True, exist_ok=True)
    for name, order in orders.items():
        records = [(c['q'], c['name'], c['lon'], c['lat'], int(i >= SIZES[0]))
                   for i, c in enumerate(order[:SIZES[1]])]
        file = name.split(' (')[0].replace(',', '').replace(' ', '-').lower() + '.gplc'
        (folder / file).write_bytes(builder.encode(records, 2))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('cache', type=Path)
    parser.add_argument('--report', type=Path)
    parser.add_argument('--packs', type=Path, help='scratch folder outside the repository')
    args = parser.parse_args()
    if args.packs and ROOT in [args.packs.resolve(), *args.packs.resolve().parents]:
        parser.error('--packs must be outside the repository')
    orders, result = compare(args.cache)
    text = json.dumps(result, indent=1, ensure_ascii=False) + '\n'
    if args.report:
        args.report.write_text(text, encoding='utf-8')
    else:
        print(text, end='')
    if args.packs:
        write_packs(orders, args.packs)
