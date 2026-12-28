#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""Each kind of geographic change is named, and an unchanged map says so. No Git history is needed."""
import importlib.util
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def load(path):
    spec = importlib.util.spec_from_file_location(Path(path).stem, ROOT / path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


m = load('tools/geographic_delta.py')
encode_cities = load('tools/places-builder/build_places.py').encode
encode_countries = load('tools/country-builder/build_countries.py').encode


def square(west, south):
    return [(False, 0, [(west, south), (west + 10, south), (west + 10, south + 10), (west, south + 10)])]


def changes(old, new, old_land, new_land, old_entries={}, new_entries={}):
    pack = lambda rows: m.cities(encode_cities(rows, 2))
    land = lambda rows: m.countries(encode_countries(rows))
    return dict(m.delta(pack(old), pack(new), land(old_land), land(new_land), old_entries, new_entries))


land = [('Westland', square(0, 0)), ('Eastland', square(20, 0))]
old = [(1, 'Alpha', 5, 5, 0), (2, 'Bravo', 25, 5, 1), (3, 'Charlie', 6, 6, 2), (4, 'Delta', 7, 7, 3)]
assert changes(old, old, land, land) == {}

entry = {'action': 'add', 'item': 'Q5', 'expect': {'label': 'Echo'}, 'reason': 'Capital.', 'review': '#1'}
new = [(1, 'Alfa', 5, 5, 0), (3, 'Charlie', 6, 7, 2), (4, 'Delta', 7, 7, 2), (5, 'Echo', 26, 6, 3),
       (6, 'Foxtrot', 100, 0, 3)]
found = changes(old, new, land, land, {}, {'Q5': entry})
assert list(found) == ['Cities added (2)', 'Cities removed (1)', 'Cities renamed (1)', 'Cities moved (1)',
                       'Size class changed (1)', 'Curation entries changed (1)'], list(found)
added = found['Cities added (2)']
assert added[0] == '**Echo** (Q5), Eastland, under 2.5 million. Capital. (#1)', added[0]
assert 'no mapped country' in added[1] and 'No curation entry' in added[1]  # nothing passes unexplained
assert found['Cities removed (1)'][0].startswith('**Bravo** (Q2), Eastland')
assert found['Cities renamed (1)'][0].startswith('Alpha is now **Alfa**')
assert found['Cities moved (1)'] == ['**Charlie** (Q3) by 111.2 km.']
assert found['Size class changed (1)'] == ['**Delta** (Q4): under 2.5 million to 2.5 to 5 million.']

# Countries: a new name on the same outline, a new outline under the same name, one gone, one new.
found = changes(old, old, land + [('Southland', square(0, -20)), ('Northland', square(0, 40))],
                [('West', square(0, 0)), ('Eastland', square(21, 0)), ('Southland', square(0, -20)),
                 ('Islands', square(50, 50))])
assert found == {'Countries renamed (1)': ['Westland is now **West**.'],
                 'Countries added (1)': ['**Islands**.'], 'Countries removed (1)': ['**Northland**.'],
                 'Country outlines changed (1)': ['**Eastland**.']}, found

# A record-only change is listed, and does not read as a change to the map.
found = changes(old, old, land, land, {'Q5': entry}, {'Q5': {**entry, 'reason': 'Seat.'}})
assert found == {'Curation entries changed (1)': ['Echo (Q5): add, edited. Seat. (#1)']}
assert 'None on the map: 4 cities' in m.report('a', 'b', old, old, list(found.items()))
assert not any(map(m.on_the_map, found))
assert 'withdrawn' in changes(old, old, land, land, {'Q5': entry})['Curation entries changed (1)'][0]

# The country of a point is the one the atlas picks. tests/test_countries.cpp asks CountryScene::pick for
# the same points in the same pack: across the date line, round the pole, in and on the edge of a hole, and on corners.
fixture = m.countries((ROOT / 'tests/data/countries.gpol').read_bytes())
NONE = 'on no mapped country (coast, small state or sea)'
for lat, lon, country in [(0, 175, 'Date line'), (0, -175, 'Date line'), (0, 0, NONE),
                          (88, 0, 'North pole'), (88, 179, 'North pole'), (-88, 0, NONE),
                          (0, 25, 'Hole country'), (0, 30, NONE), (0, 32, NONE), (0, 20, 'Hole country'),
                          (-10, 170, 'Date line'), (80, 45, 'North pole'), (3, 28, NONE)]:
    assert m.country_at(lon, lat, fixture) == country, (lat, lon, m.country_at(lon, lat, fixture))
# A hole belongs to one outline: a second outline that fills it holds the point. The hole's parent is
# counted within its country, so another ring in an earlier country is no change to this one.
ring = lambda west, south, size: [(west, south), (west + size, south), (west + size, south + size),
                                  (west, south + size)]
holed = [(False, 0, ring(0, 0, 10)), (True, 0, ring(4, 4, 2))]
filled = holed + [(False, 2, ring(4, 4, 2))]
pack = lambda *rows: m.countries(encode_countries(list(rows)))
assert m.country_at(5, 5, pack(('Ringland', holed))) == NONE
assert m.country_at(5, 5, pack(('Ringland', filled))) == 'Ringland'
two = [(False, 0, ring(30, 0, 5)), (False, 1, ring(40, 0, 5))]
assert changes(old, old, [('Aland', two[:1]), ('Ringland', holed)], [('Aland', two), ('Ringland', holed)]) \
    == {'Country outlines changed (1)': ['**Aland**.']}

# The committed packs read back whole.
assert len(m.cities((ROOT / m.CITIES).read_bytes())) == 323
shipped = m.countries((ROOT / m.COUNTRIES).read_bytes())
assert len(shipped) == 177 and m.country_at(2.35, 48.86, shipped) == 'France'
print('ok')
