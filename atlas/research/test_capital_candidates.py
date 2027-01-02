#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""Special cases cannot slip through as ordinary ones, and nothing here reads as an approval."""
import copy
import json
import unittest

from capital_candidates import CASES, decide
from country_selection import reviewed_seeds
from coverage_audit import ROOT, cities


def place(country, item, national=0, other=0, kind='Admin-0 capital'):
    return {'ADM0_A3': country, 'WIKIDATAID': item, 'ADM0CAP': str(national), 'CAPALT': str(other),
            'FEATURECLA': kind}, [[(0, 0)]]


class Decisions(unittest.TestCase):
    countries = [{'ADM0_A3': code} for code in ('AAA', 'BBB', 'CCC')]
    rows = [place('AAA', 'Q1', 1), place('AAA', 'Q2', kind='Admin-0 region capital'),
            place('BBB', 'Q3', 1), place('BBB', 'Q4', 0, 1, 'Admin-0 capital alt'),
            place('XXX', 'Q5'), place('AAA', 'Q6', kind='Populated place')]
    cases = {'code_aliases': {'XXX': 'CCC'}, 'cases': [
        {'country': 'BBB', 'places': {'Q4': ['propose', 'national'], 'Q3': ['hold', None]}, 'note': 'n',
         'evidence': ['e']},
        {'country': 'CCC', 'places': {'Q5': ['propose', 'national']}, 'note': 'n', 'evidence': ['e']}]}

    def test_one_flag_and_no_rival_is_ordinary_and_a_regional_seat_is_no_rival(self):
        got = decide(self.countries, self.rows, self.cases)
        self.assertEqual((got['AAA'][0], got['AAA'][3]), ('ordinary', {0: ('propose', 'national')}))
        self.assertEqual(got['BBB'][3], {3: ('propose', 'national'), 2: ('hold', None)})
        self.assertEqual(got['CCC'][3], {4: ('propose', 'national')})  # joined through the code alias

    def test_without_a_written_case_nothing_is_proposed(self):
        got = decide(self.countries, self.rows, {**self.cases, 'cases': []})
        for code in ('BBB', 'CCC'):  # an alternative capital; a class without a flag
            self.assertEqual(got[code][0], 'unreviewed')
            self.assertFalse([d for d, _ in got[code][3].values() if d == 'propose'])
        twice = decide(self.countries, self.rows + [place('AAA', 'Q7', 1)], self.cases)
        self.assertEqual(twice['AAA'][0], 'unreviewed')

    def test_a_case_must_name_one_source_record_of_its_own_country(self):
        for change in (lambda c: c['cases'][0]['places'].update(Q9=['hold', None]),
                       lambda c: c['cases'][0]['places'].update(Q1=['hold', None]),
                       lambda c: c['cases'].append(c['cases'][0]),
                       lambda c: c['cases'][0].update(country='ZZZ')):
            bad = copy.deepcopy(self.cases)
            change(bad)
            with self.assertRaises(ValueError):
                decide(self.countries, self.rows, bad)
        with self.assertRaises(ValueError):
            decide(self.countries, self.rows + [place('BBB', 'Q4')], self.cases)


class CommittedReport(unittest.TestCase):
    report = json.loads((ROOT / 'atlas/reports/capital-candidates.json').read_text())
    cases = json.loads(CASES.read_text())

    def test_every_special_case_is_explained(self):
        special = {r['code']: r for r in self.report['countries'] if r['kind'] == 'special'}
        self.assertEqual(set(special), {c['country'] for c in self.cases['cases']})
        for row in special.values():
            self.assertTrue(row['note'] and row['evidence'], row['country'])
        self.assertEqual(len(self.report['countries']), 177)

    def test_no_proposal_is_already_in_the_pack(self):
        shipped = {f'Q{c["q"]}' for c in cities((ROOT / 'data/cities.gplc').read_bytes())}
        new = [p for r in self.report['countries'] for p in r['places'] if p['decision'] == 'propose']
        self.assertEqual(len(new), self.report['summary']['proposed'])
        self.assertEqual(len({p['item'] for p in new}), len(new))
        self.assertFalse(shipped & {p['item'] for p in new})

    def test_a_proposal_is_not_an_approval(self):
        self.assertIn('no entry is approved', self.report['status'])
        self.assertFalse([p for r in self.report['countries'] for p in r['places'] if 'status' in p])
        item = next(p for r in self.report['countries'] for p in r['places'] if p['decision'] == 'propose')
        with self.assertRaises((ValueError, KeyError)):
            reviewed_seeds({'source_sha256': 'x', 'seeds': [item]}, [], 'x')


if __name__ == '__main__':
    unittest.main()
