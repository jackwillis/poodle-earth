#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""Rank the shipped cities by Natural Earth's MIN_ZOOM alone (#38, #153). Changes no pack.

    natural_earth_rank.py CACHE --report atlas/reports/natural-earth-rank.json

A city takes the zoom at which Natural Earth first shows it. The size classes are cut at Natural
Earth's own steps (STEPS), so no other measure decides who is in a class: a cut at a fixed number of
cities would fall inside a group of equal rank and need one.

A city that cannot be matched with confidence goes in the last class. It keeps its place in the
catalog and is marked at the closest zoom. Nothing is guessed from its population or its neighbours;
the report lists each such city with the reason and the nearest matched city.
"""
import argparse
import json
from pathlib import Path

from coverage_audit import fold, km, load

STEPS = (2.7, 3.7, 4.0)  # the last MIN_ZOOM in classes 0, 1 and 2; everything later is class 3
LAST_CLASS = len(STEPS)
SAME_ITEM_KM = 50  # Natural Earth gives Pyongyang's Wikidata item to a town 94 km away as well
SAME_NAME_KM = 30


def matches(city, places):
    """The Natural Earth places that are this city, and why."""
    near = [(p, km(city['v'], p['v'])) for p in places]
    same = [p for p, d in near if p['q'] == city['q'] and d <= SAME_ITEM_KM]
    if same:
        return same, 'same Wikidata item'
    return [p for p, d in near if d <= SAME_NAME_KM and
            fold(city['name']) in (fold(p['name']), fold(p['name_en']))], 'same name nearby'


def size_class(zoom):
    return next((i for i, last in enumerate(STEPS) if zoom <= last), LAST_CLASS)


def rank(cities, places):
    """One row a city, in the order given."""
    rows = []
    for c in cities:
        found, why = matches(c, places)
        row = {'name': c['name'], 'item': 'Q%d' % c['q'], 'class_today': c['tier']}
        if len(found) == 1:
            p = found[0]
            row.update({'class': size_class(p['zoom']), 'min_zoom': p['zoom'], 'match': why,
                        'natural_earth_name': p['name'], 'km': round(km(c['v'], p['v']), 1)})
        else:
            row.update({'class': LAST_CLASS, 'min_zoom': None,
                        'match': 'none' if not found else 'more than one'})
        rows.append(row)
    known = [(c, r) for c, r in zip(cities, rows) if r['min_zoom'] is not None]
    for c, r in zip(cities, rows):
        if r['min_zoom'] is None and known:
            d, name = min((km(c['v'], other['v']), row['name']) for other, row in known)
            r['nearest_matched_city'] = [name, round(d, 1)]
    return rows


def summary(cache):
    pack, _, _, _, places, _ = load(cache)
    rows = rank(pack, places)
    # A better-ranked place that is not in the atlas, close enough that a reader may take it for the
    # city. Candidates for a reviewed exception, nothing more.
    shipped = {c['q'] for c in pack}
    shadowed = []
    for c, r in zip(pack, rows):
        for p in places:
            if (p['q'] not in shipped and r['min_zoom'] is not None and
                    size_class(p['zoom']) < r['class'] and km(c['v'], p['v']) <= SAME_NAME_KM):
                shadowed.append({'name': c['name'], 'class': r['class'], 'neighbour': p['name'],
                                 'neighbour_class': size_class(p['zoom']),
                                 'km': round(km(c['v'], p['v']), 1)})
    classes = range(LAST_CLASS + 1)
    return {'schema': 1, 'steps': list(STEPS),
            'cities_in_class': [sum(r['class'] == i for r in rows) for i in classes],
            'cities_in_class_today': [sum(r['class_today'] == i for r in rows) for i in classes],
            'unmatched': [r for r in rows if r['min_zoom'] is None],
            'better_ranked_neighbour_not_in_the_atlas': shadowed, 'cities': rows}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('cache', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    result = summary(args.cache)
    rows = ',\n  '.join(json.dumps(r, ensure_ascii=False) for r in result.pop('cities'))
    head = json.dumps(result, indent=1, ensure_ascii=False)
    args.report.write_text(f'{head[:-2]},\n "cities": [\n  {rows}\n ]\n}}\n', encoding='utf-8')
