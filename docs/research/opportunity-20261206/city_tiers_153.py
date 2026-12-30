#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""Research helper for the #153 interim tier proposal (2026-12-06). Not used by any build.

Compares the shipped city tiers with (a) the latest dated best-rank Wikidata population, (b) Natural
Earth 10m POP_MIN and POP_MAX joined by Wikidata ID, and (c) country-local rank caps. Reports which
tier-0 items are administrative units. Writes nothing into the repository.

Usage: python3 -I city_tiers_153.py <repo root> <ne_10m_populated_places.dbf> <wikidata cache.json>
The cache is fetched from the Wikidata API (wbgetentities, generic User-Agent) when the file does
not exist; it is current Wikidata, not part of the retained 2026-11-02 pin.
"""
import collections
import importlib.util
import json
import os
import struct
import sys
import time
import urllib.request

ROOT, DBF, CACHE = sys.argv[1:4]
spec = importlib.util.spec_from_file_location('bp', ROOT + '/tools/places-builder/build_places.py')
bp = importlib.util.module_from_spec(spec)
spec.loader.exec_module(bp)
SNAP = ROOT + '/data/wikidata-cities-large-20261102.json'
snap = json.load(open(SNAP))['results']['bindings']
qid_of = lambda r: int(r['item']['value'].rsplit('/Q', 1)[1])
snap_pop = {qid_of(r): float(r['pop']['value']) for r in snap}
country = {qid_of(r): r['country']['value'].rsplit('/', 1)[1] for r in snap}
selected = bp.large_source(SNAP)
shipped = {q: t for q, _, _, _, t in selected}
name = {q: n for q, n, _, _, _ in selected}

UA = {'User-Agent': 'poodle-earth-research/0.1 (data verification)'}
def fetch(ids, props):
    out = {}
    for i in range(0, len(ids), 50):
        url = ('https://www.wikidata.org/w/api.php?action=wbgetentities&languages=en&format=json'
               '&props=' + props + '&ids=' + '|'.join(ids[i:i + 50]))
        out.update(json.load(urllib.request.urlopen(urllib.request.Request(url, headers=UA), timeout=60))['entities'])
        time.sleep(1)
    return out
if not os.path.exists(CACHE):
    json.dump(fetch(['Q%d' % q for q in shipped], 'labels|descriptions|claims'), open(CACHE, 'w'))
E = json.load(open(CACHE))

def statements(q):
    out = []
    for s in E['Q%d' % q]['claims'].get('P1082', []):
        v = s['mainsnak'].get('datavalue', {}).get('value')
        if v:
            t = [x['datavalue']['value']['time'] for x in s.get('qualifiers', {}).get('P585', []) if 'datavalue' in x]
            out.append((float(v['amount']), s['rank'], t[0] if t else None))
    return out
def best_latest(q):
    st = statements(q)
    best = [s for s in st if s[1] == 'preferred'] or [s for s in st if s[1] == 'normal']
    dated = [s for s in best if s[2]]
    return (max(dated, key=lambda s: s[2]) if dated else max(best))[0] if best else None
p31 = {q: {s['mainsnak']['datavalue']['value']['id'] for s in E['Q%d' % q]['claims'].get('P31', [])
           if 'datavalue' in s['mainsnak']} for q in shipped}
# Classes whose population covers a whole administrative unit, including rural territory.
ADMIN = {'Q748149': 'prefecture-level city of China', 'Q250811': 'sub-province-level division',
         'Q1208802': 'direct-administered municipality', 'Q2716259': 'metropolitan municipality in Turkey',
         'Q1381899': 'municipality of Vietnam', 'Q1907114': 'metropolitan area',
         'Q10864048': 'first-level administrative division'}

def dbf(path):
    b = open(path, 'rb').read()
    n, hl, rl = struct.unpack_from('<IHH', b, 4)
    fields, o = [], 32
    while b[o] != 0x0D:
        fields.append((b[o:o + 11].split(b'\0')[0].decode(), b[o + 16]))
        o += 32
    for i in range(n):
        r, p, d = b[hl + i * rl:hl + (i + 1) * rl], 1, {}
        for f, ln in fields:
            d[f] = r[p:p + ln].decode('utf-8', 'replace').strip()
            p += ln
        yield d
ne = {}
for d in dbf(DBF):
    if d.get('WIKIDATAID', '').startswith('Q'):
        ne.setdefault(int(d['WIKIDATAID'][1:]), d)

tier = bp.tier_of
print('selected', len(shipped), 'joined to NE 10m by Wikidata ID', sum(q in ne for q in shipped))
print('\nshipped tier 0: name | country | snapshot max | latest dated best-rank | NE POP_MIN | NE POP_MAX | admin class')
for q in sorted((q for q in shipped if shipped[q] == 0), key=lambda q: -snap_pop[q]):
    n = ne.get(q, {})
    print(' | '.join([name[q], country[q], '%.0f' % snap_pop[q], '%.0f' % (best_latest(q) or 0),
                      n.get('POP_MIN', '-'), n.get('POP_MAX', '-'),
                      ', '.join(ADMIN[c] for c in sorted(p31[q] & ADMIN.keys()))]))
print('\nadministrative-unit items among all selected:', sum(bool(p31[q] & ADMIN.keys()) for q in shipped))
for label, value in [('latest dated best-rank', best_latest),
                     ('NE POP_MIN', lambda q: float(ne[q]['POP_MIN']) if q in ne else None),
                     ('NE POP_MAX', lambda q: float(ne[q]['POP_MAX']) if q in ne else None)]:
    moves = collections.Counter((shipped[q], tier(value(q))) for q in shipped if value(q))
    print('%s: %d tiers change; transitions %s' % (label, sum(v for (a, b), v in moves.items() if a != b), sorted(moves.items())))

# The exact algorithm in city-tiers-interim-153.md section 2.
def country_key(q):
    """The per-country cap's key: the snapshot's country, or the item itself when it has none."""
    row = next(r for r in snap if qid_of(r) == q)
    return row['country']['value'] if 'country' in row else row['item']['value']
key = {q: country_key(q) for q in shipped}
rank = {}
for c in set(key.values()):
    for i, q in enumerate(sorted((q for q in shipped if key[q] == c), key=lambda q: (-snap_pop[q], q))):
        rank[q] = i + 1                                # ties: lower Q number ranks first, as in the cap
def rank_floor(k, bounds):                             # bounds (2, 6, 12): rank 1-2 -> 0, 3-6 -> 1, ...
    return next((t for t, b in enumerate(bounds) if k <= b), len(bounds))
def capped(q, bounds=(2, 6, 12)):
    return max(shipped[q], rank_floor(rank[q], bounds))   # a floor: a city is never named earlier
def promoted(q, bounds=(2, 6)):
    return 0 if rank[q] == 1 and snap_pop[q] >= 5e6 else capped(q, bounds)
variants = {'A: floor for tier 0 only (2,)': lambda q: capped(q, (2,)),
            'B: demotion-only cap, floors (2, 6) [recommended]': lambda q: capped(q, (2, 6)),
            'B+P: B plus promotion of each country\'s largest city >= 5M': promoted,
            'C: floors (2, 6, 12)': capped}
print()
for label, rule in variants.items():
    t = {q: rule(q) for q in shipped}
    changed = [q for q in t if t[q] != shipped[q]]
    print('%s | tiers %s | changed %d %s | China per tier %s | tier 0: %s' % (
        label, [sum(v == k for v in t.values()) for k in range(4)], len(changed),
        dict(collections.Counter(country[q] for q in changed)),
        [sum(1 for q in t if t[q] == k and country[q] == 'Q148') for k in range(4)],
        ', '.join(sorted(name[q] for q in t if t[q] == 0))))

def area_km2(q):
    for s in sorted(E['Q%d' % q]['claims'].get('P2046', []), key=lambda s: s['rank'] != 'preferred'):
        v = s['mainsnak'].get('datavalue', {}).get('value')
        if v and v['unit'].endswith('/Q712226'):
            return float(v['amount'])
print('\nexamples: name | Q | country rank | snapshot population | area km2 | people per km2 | tier now | B (2,6) | B+P | C (2,6,12)')
for n in ['Shanghai', 'Beijing', 'Chengdu', 'Shenzhen', 'Tianjin', "Xi'an", 'Hangzhou', 'Baoding', 'Qingdao',
          'Harbin', 'Wenzhou', 'Quanzhou', 'Tokyo', 'Lagos', 'Istanbul', 'Seoul', 'New York City', 'London',
          'Mexico City', 'Bogot\u00e1', 'Sydney', 'Melbourne', 'Kabul']:
    q = next(q for q in shipped if name[q] == n)
    a = area_km2(q)
    print(' | '.join([n, 'Q%d' % q, str(rank[q]), '%.0f' % snap_pop[q], '%.0f' % a if a else '-',
                      '%.0f' % (snap_pop[q] / a) if a else '-', str(shipped[q]), str(capped(q, (2, 6))), str(promoted(q, (2, 6))), str(capped(q))]))
