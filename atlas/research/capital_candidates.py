#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""List capitals the atlas could add, for review (#151). Approves nothing and changes no pack.

    capital_candidates.py CACHE [--report FILE] [--table]

Every mapped country gets one row. A country with exactly one place flagged as national capital by the
pinned Natural Earth layer, and no other claim, is an ordinary case. Every other country must have an
entry in atlas/qa/capital-cases.json, written by hand; the tool stops if one is missing or names a
place the source does not have. Each candidate carries the source record's hash in the form that
country_selection.reviewed_seeds needs, so an approval can later be tied to exactly this record.
"""
import argparse
from collections import Counter
import json
from pathlib import Path

from country_selection import adapt, basis
import coverage_audit as audit
from sources import locked_sources, read_source

CASES = audit.ROOT / 'atlas/qa/capital-cases.json'
FLOOR = 1000000


def claims(rows):
    """Places the source connects with a capital role in any of its three ways of saying so."""
    out = []
    for i, (row, _) in enumerate(rows):
        flags = (float(row['ADM0CAP'] or 0) == 1, float(row['CAPALT'] or 0) == 1)
        if any(flags) or row['FEATURECLA'].startswith('Admin-0'):
            out.append((i, *flags))
    return out


def decide(countries, rows, cases):
    """country code -> (kind, note, evidence, {place index: (decision, role)})."""
    alias, handwritten = cases['code_aliases'], {c['country']: c for c in cases['cases']}
    mapped = {row['ADM0_A3'] for row in countries}
    if len(handwritten) != len(cases['cases']) or not handwritten.keys() <= mapped:
        raise ValueError('a case is repeated or names no mapped country')
    claimed = {}
    for i, national, other in claims(rows):
        code = alias.get(rows[i][0]['ADM0_A3'], rows[i][0]['ADM0_A3'])
        claimed.setdefault(code, []).append((i, national, other))
    by_item = {}
    for i, (row, _) in enumerate(rows):
        by_item.setdefault(row['WIKIDATAID'], []).append(i)
    out = {}
    for code in sorted(mapped):
        found, case = claimed.get(code, []), handwritten.get(code)
        national = [i for i, n, _ in found if n]
        # A seat of a region inside the country (class only, no flag) does not make it a special case.
        rivals = [i for i, n, other in found if other or
                  not n and rows[i][0]['FEATURECLA'] == 'Admin-0 capital']
        if case is None:
            if len(national) != 1 or rivals:
                out[code] = ('unreviewed', 'The source gives several claims, or none.', ['source'],
                             {i: ('hold', None) for i, _, _ in found})
                continue
            out[code] = ('ordinary', '', ['source'], {national[0]: ('propose', 'national')})
            continue
        places = {}
        for item, (decision, role) in case['places'].items():
            here = [i for i in by_item.get(item, [])
                    if alias.get(rows[i][0]['ADM0_A3'], rows[i][0]['ADM0_A3']) == code]
            if len(here) != 1:
                raise ValueError(f'{code}: {item} matches {len(here)} source records')
            places[here[0]] = decision, role
        out[code] = ('special', case['note'], case['evidence'], places)
    return out


def build(cache):
    lock = {s['id']: s for s in locked_sources()}['ne_10m_populated_places']
    rows = read_source(lock, cache)[1]
    records = adapt(rows)
    pack, _, countries, _, places, _ = audit.load(cache)
    cases = json.loads(CASES.read_text())
    decided = decide(countries.rows, rows, cases)
    stand_ins = {c['country']: c['shown_as'] for c in cases['cases'] if 'shown_as' in c}
    items = Counter(row['WIKIDATAID'] for row, _ in rows)
    out = []
    for row in countries.rows:
        code = row['ADM0_A3']
        kind, note, evidence, chosen = decided[code]
        listed = []
        shown = [p['city'] for p in places if p['city'] and p['capital'] and p['country'] == code]
        if code in stand_ins:  # the atlas shows the capital under another item
            shown += [c for c in pack if f'Q{c["q"]}' == stand_ins[code]]
            if not shown:
                raise ValueError(f'{code}: shown_as is not in the pack')
        for i, (decision, role) in chosen.items():
            p = places[i]
            near = min(pack, key=lambda c: audit.km(c['v'], p['v']))
            away = audit.km(near['v'], p['v'])
            at = countries.at(p['lon'], p['lat'])
            on = None if at is None else countries.rows[at]['ADM0_A3']
            checks = []
            if p['city']:
                decision = 'in the atlas'
            elif away <= audit.SAME_PLACE_KM:
                checks.append(f'{away:.0f} km from {near["name"]}, already shown')
            if items[rows[i][0]['WIKIDATAID']] != 1 or not p['q']:
                checks.append('the Wikidata item is missing or repeated in the source')
            if any(audit.fold(c['name']) == audit.fold(p['name_en']) for c in pack if c is not p['city']):
                checks.append('another shown city has this name')
            if on != code:
                checks.append('the dot falls ' + ('on no mapped land' if on is None else 'inside ' + on))
            if audit.fold(p['name']) != audit.fold(p['name_en']):
                checks.append(f'names differ: {p["name"]!r}, English {p["name_en"]!r}')
            listed.append({'name': p['name_en'], 'item': f'Q{p["q"]}', 'decision': decision, 'role': role,
                           'source_id': rows[i][0]['NE_ID'], 'basis_sha256': basis(records[i]),
                           'source_claim': {k: rows[i][0][k] for k in
                                            ('FEATURECLA', 'ADM0CAP', 'CAPALT', 'CAPIN')},
                           'natural_earth_population': int(p['population']),
                           'under_one_million': p['population'] < FLOOR,
                           'position': [round(p['lon'], 4), round(p['lat'], 4)], 'checks': checks})
        # Two proposals in one country must not be one place either.
        proposed = [i for i, (d, _) in chosen.items() if d == 'propose']
        for i in proposed:
            for j in proposed:
                if i < j and audit.km(places[i]['v'], places[j]['v']) <= audit.SAME_PLACE_KM:
                    raise ValueError(f'{code}: two proposals within {audit.SAME_PLACE_KM} km')
        out.append({'country': row['ADMIN'], 'code': code, 'kind': kind, 'note': note,
                    'evidence': evidence, 'already_shown': sorted({c['name'] for c in shown}),
                    'places': listed})
    if left := [r['code'] for r in out if r['kind'] == 'unreviewed']:
        raise ValueError('no case written for ' + ', '.join(left))
    new = [p for r in out for p in r['places'] if p['decision'] == 'propose']
    return {'schema': 1, 'status': 'proposed for owner review; no entry is approved',
            'source_sha256': lock['sha256'],
            'summary': {'mapped_countries': len(out),
                        'kinds': dict(sorted(Counter(r['kind'] for r in out).items())),
                        'proposed': len(new), 'proposed_countries':
                            sum(any(p['decision'] == 'propose' for p in r['places']) for r in out),
                        'proposed_under_one_million': sum(p['under_one_million'] for p in new),
                        'roles': dict(sorted(Counter(p['role'] for p in new).items())),
                        'held': sum(p['decision'] == 'hold' for r in out for p in r['places']),
                        'countries_without_a_shown_or_proposed_place': [
                            r['country'] for r in out if not r['already_shown'] and not
                            any(p['decision'] in ('propose', 'in the atlas') for p in r['places'])]},
            'countries': sorted(out, key=lambda r: r['country'])}


def table(result):
    for r in result['countries']:
        for p in r['places']:
            if p['decision'] == 'propose':
                yield f'| {r["country"]} | {p["name"]} ({p["item"]}) | {p["role"]} | ' \
                      f'{p["natural_earth_population"]:,} | {"; ".join(p["checks"])} |'


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('cache', type=Path)
    parser.add_argument('--report', type=Path)
    parser.add_argument('--table', action='store_true')
    args = parser.parse_args()
    result = build(args.cache)
    if args.report:
        args.report.write_text(json.dumps(result, indent=1, ensure_ascii=False) + '\n')
    print('\n'.join(table(result)) if args.table else json.dumps(result['summary'], indent=1,
                                                               ensure_ascii=False))
