#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""Compare rules for which city dots to show at each zoom (#38). Changes no pack and no reader code.

    city_visibility.py CACHE CORE_LIBRARY FONTS OUT.json [--capitals capital-candidates.json]

CACHE holds the locked Natural Earth archives, CORE_LIBRARY is libglobe_core.a from a build of this
tree, and FONTS is a folder with LiberationSans-Regular.ttf and LiberationSans-Bold.ttf. Needs g++
and Pillow.

Six orders of the same 323 cities are crossed with six admission rules. Every city stays in the
catalog. Five orders fill the size classes to today's counts (31, 78, 127, 323), so all have the same
budget at a zoom. The sixth is natural_earth_rank.py: Natural Earth alone, its classes cut at its own
steps. With --capitals, the proposed capitals of #151 are added after the
323 cities, in the last size class, and only today's order is run.
"""
import argparse
import csv
import json
from pathlib import Path
import subprocess
import tempfile

from coverage_audit import ROOT, km, load
from natural_earth_rank import LAST_CLASS, rank
from selection_policies import by_isolation, by_natural_earth, by_population

DOMINANCE_KM = 400
SIZES = (31, 78, 127)  # cities in classes 0, 0-1 and 0-2 today
ALONE = 'Natural Earth alone, its own steps'
# Cities most readers would expect on a map of their region. Written down before the first run, by
# hand, from no ranking compared here. It is an editorial list: edit it, but not to favour a rule.
ANCHORS = '''London; Paris; Berlin; Madrid; Rome; Moscow; Istanbul; Cairo; Lagos; Nairobi; Johannesburg;
Cape Town; Kinshasa; Casablanca; Addis Ababa; Dubai; Riyadh; Tehran; Baghdad; Karachi; Delhi; Mumbai;
Dhaka; Bangkok; Singapore; Jakarta; Manila; Beijing; Shanghai; Hong Kong; Tokyo; Seoul; Sydney;
Melbourne; New York City; Los Angeles; Chicago; Toronto; Mexico City; Havana; Bogota; Lima; Santiago;
Buenos Aires; Sao Paulo; Rio de Janeiro'''.replace('\n', ' ').split('; ')
VIEWS = {'Europe': (48, 12), 'East Asia': (33, 118), 'South Asia': (22, 80), 'Southeast Asia': (5, 112),
         'Middle East': (30, 45), 'West Africa': (10, 2), 'Southern Africa': (-18, 27),
         'North America': (40, -95), 'Central America': (17, -88), 'South America': (-18, -58),
         'Australia': (-27, 138), 'Central Asia': (48, 75)}


def interleaved(cities, population):
    """The better of a city's two places, in Natural Earth's order and in isolation's."""
    a, b = ({c['q']: i for i, c in enumerate(order(cities, population))}
            for order in (by_natural_earth, by_isolation))
    return sorted(cities, key=lambda c: (min(a[c['q']], b[c['q']]), a[c['q']]))


def dominated_last(cities, population):
    """Natural Earth's order, with a city near an earlier one moved behind all that stand alone."""
    first, rest = [], []
    for c in by_natural_earth(cities, population):
        near = any(km(c['v'], d['v']) < DOMINANCE_KM for d in first)
        (rest if near else first).append(c)
    return first + rest


ORDERS = {'population (today)': by_population, 'isolation': by_isolation,
          'Natural Earth': by_natural_earth, 'Natural Earth and isolation': interleaved,
          f'Natural Earth, {DOMINANCE_KM} km apart first': dominated_last}


def font_line(index, path, size):
    from PIL import ImageFont
    font = ImageFont.truetype(str(path), size)
    ascent = -font.getbbox('H', anchor='ls')[1]
    descent = font.getbbox('gpy', anchor='ls')[3]
    return '\t'.join(['font', str(index), str(ascent), str(descent)] +
                     [str(round(font.getlength(chr(c)))) for c in range(32, 127)])


def proposed(path):
    """The capitals that capital_candidates.py proposes: longitude, latitude, country code, name."""
    report = json.loads(path.read_text(encoding='utf-8'))
    return [(*place['position'], country['code'], place['name']) for country in report['countries']
            for place in country['places'] if place['decision'] == 'propose']


def inputs(cache, fonts, capitals=()):
    pack, _, _, _, places, _ = load(cache)
    for c in pack:
        c.update(ne_zoom=99.0, ne_capital=False)
    for p in places:
        c = p['city']
        if c is not None:
            c['ne_capital'] |= p['capital']
            c['ne_zoom'] = min(c['ne_zoom'], p['zoom'])
    row = {c['q']: i for i, c in enumerate(pack)}
    missing = sorted(set(ANCHORS) - {c['name'] for c in pack})
    lines = [font_line(0, fonts / 'LiberationSans-Bold.ttf', 12),
             font_line(1, fonts / 'LiberationSans-Regular.ttf', 12),
             font_line(2, fonts / 'LiberationSans-Regular.ttf', 10)]
    lines += [f'city\t{row[c["q"]]}\t{int(c["ne_capital"])}\t{int(c["name"] in ANCHORS)}\t'
              f'{c["wikidata_country"]}' for c in pack]
    lines += [f'extra\t{lat}\t{lon}\t{code}\t{name}' for lon, lat, code, name in capitals]
    first = {}
    classes = {row['item']: row['class'] for row in rank(pack, places)}
    size_class = lambda c: classes['Q%d' % c['q']]
    orders = {name: (order(pack, lambda c: c['population']), SIZES) for name, order in ORDERS.items()}
    orders[ALONE] = (sorted(pack, key=lambda c: (size_class(c), c['q'])),
                     [sum(size_class(c) <= i for c in pack) for i in range(LAST_CLASS)])
    for name, (ranked, sizes) in list(orders.items())[:1 if capitals else None]:
        first[name] = [c['name'] for c in ranked[:sizes[0]]]
        ids = [row[c['q']] for c in ranked] + list(range(len(pack), len(pack) + len(capitals)))
        lines.append('\t'.join(str(field) for field in ('order', name, *sizes, *ids)))
    lines += [f'view\tnamed\t{lat}\t{lon}' for lat, lon in VIEWS.values()]
    lines += [f'view\tlattice\t{lat}\t{lon}' for lat in range(-40, 61, 20) for lon in range(-173, 180, 24)]
    return lines, missing, first


def run(cache, library, fonts, capitals=()):
    lines, missing, first = inputs(cache, fonts, capitals)
    with tempfile.TemporaryDirectory() as folder:
        program, data = Path(folder) / 'visibility', Path(folder) / 'input.tsv'
        data.write_text('\n'.join(lines) + '\n')
        subprocess.run(['g++', '-std=c++20', '-O2', '-Wall', '-Wextra', '-I', ROOT / 'include',
                        ROOT / 'atlas/research/city_visibility.cpp', library, '-o', program], check=True)
        done = subprocess.run([program, ROOT, data], check=True, capture_output=True, text=True)
    rows = list(csv.DictReader(done.stdout.splitlines(), delimiter='\t'))
    for row in rows:
        for key, value in row.items():
            if key not in ('ranking', 'rule', 'group', 'size'):
                row[key] = float(value)
        if capitals:  # the pack names countries by Wikidata item and the candidates by code
            del row['countries_with_dot']
    return {'schema': 1, 'added_capitals': len(capitals), 'dominance_km': DOMINANCE_KM,
            'anchors_not_in_the_pack': missing,
            'anchors': ANCHORS, 'named_views': {k: list(v) for k, v in VIEWS.items()},
            'first_class': first, 'rows': rows}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('cache', type=Path)
    parser.add_argument('library', type=Path)
    parser.add_argument('fonts', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--capitals', type=Path)
    args = parser.parse_args()
    result = run(args.cache, args.library, args.fonts, proposed(args.capitals) if args.capitals else ())
    # One row a line: compact, and a changed figure is a one-line difference.
    rows = ',\n  '.join(json.dumps(row) for row in result.pop('rows'))
    head = json.dumps(result, indent=1, ensure_ascii=False)
    args.output.write_text(f'{head[:-2]},\n "rows": [\n  {rows}\n ]\n}}\n', encoding='utf-8')
