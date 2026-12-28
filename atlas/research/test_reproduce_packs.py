#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""Every status is reachable, and none of the failures reads as a reproduction. Stdlib only."""
import copy
import hashlib
import json
from pathlib import Path
import tempfile
import unittest

from baseline import inventory
import reproduce_packs as m
from sources import locked_sources

CITY = next(r for r in m.RUNS if 'data/cities.gplc' in r['outputs'])
STARTER = next(r for r in m.RUNS if 'tests/data/cities-starter19.gplc' in r['outputs'])

LEDGER = (m.ROOT / 'data/SOURCES.md').read_text()


def disagreements(packs, report, ledger):
    """The shipped packs against two records that regenerating baseline.json does not touch: the last
    rebuild from the pinned sources, and the hash written in the source ledger."""
    rebuilt = {row['artifact']: row for row in report['artifacts']}
    out = []
    for pack in packs:
        row = rebuilt.get(pack['path'], {})
        if row.get('status') != 'identical' or row.get('rebuilt_sha256') != pack['sha256']:
            out.append(pack['path'] + ': no rebuild of these bytes in pack-reproduction.json')
        if pack['sha256'] not in ledger:
            out.append(pack['path'] + ': hash not in data/SOURCES.md')
    return out


class Records(unittest.TestCase):
    def setUp(self):
        self.packs = inventory()['packs']
        self.report = json.loads((m.ROOT / 'atlas/reports/pack-reproduction.json').read_text())

    def test_packs_match_the_rebuild_report_and_the_ledger(self):
        self.assertEqual(disagreements(self.packs, self.report, LEDGER), [])

    def test_regenerating_the_baseline_alone_does_not_hide_a_changed_pack(self):
        changed = copy.deepcopy(self.packs)
        changed[0]['sha256'] = '0' * 64  # what a regenerated baseline.json would accept
        self.assertEqual(len(disagreements(changed, self.report, LEDGER)), 2)
        for artifact in self.report['artifacts']:
            artifact['status'] = 'input-missing'
        self.assertEqual(len(disagreements(self.packs, self.report, LEDGER)), len(self.packs))

    def test_every_production_input_has_one_pin_and_one_record(self):
        pins = m.external_inputs()
        locked = {s['path']: s for s in locked_sources()}
        listed = json.loads((m.ROOT / 'atlas/production-sources.json').read_text())['sources']
        self.assertEqual(sorted(pins), sorted([n for n in pins if n in locked] +
                                              [s['file'] for s in listed]))
        for name in pins.keys() & locked.keys():
            self.assertEqual(pins[name], locked[name]['sha256'])
        for source in listed:
            self.assertNotIn('sha256', source)
            builder, constant = source['pin'].split(':')
            self.assertEqual(getattr(m.load(builder), constant), pins[source['file']])
            for fact in (pins[source['file']], source['url'], format(source['bytes'], ',')):
                self.assertIn(fact, LEDGER)

    def test_an_edition_layer_and_its_gzip_copy_are_separate_claims(self):
        layer = {'sha256': 'a', 'gzip_sha256': 'b'}
        old = {'compact': {'layers': {'rivers': layer, 'lakes': layer}}}
        new = {'compact': {'layers': {'rivers': {**layer, 'gzip_sha256': 'c'}, 'places': layer}}}
        rows = {row['layer']: row for row in m.compare_editions(old, new)}
        self.assertEqual((rows['compact/rivers']['status'], rows['compact/rivers']['gzip']),
                         ('identical', 'different'))
        self.assertEqual(rows['compact/lakes']['status'], 'different')
        self.assertEqual(rows['compact/places']['status'], 'different')
        new['compact']['layers']['rivers']['sha256'] = 'd'
        self.assertEqual(m.compare_editions(old, new)[-1]['status'], 'different')


class Reproduction(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.dir = Path(folder.name)

    def one(self, run, **kwargs):
        rows = m.reproduce(self.dir / 'out', [self.dir], [run], **kwargs)
        self.assertEqual(len(rows), len(run['outputs']))
        return rows[0]

    def test_every_pack_has_a_recipe(self):
        self.assertEqual(m.uncovered(), [])

    def test_the_committed_responses_rebuild_both_city_packs(self):
        for run in (CITY, STARTER):
            self.assertEqual(self.one(run)['status'], 'identical')

    def test_a_different_result_is_reported_with_its_offset(self):
        # The starter response, compared with the full pack.
        row = self.one({**STARTER, 'outputs': {'data/cities.gplc': 'cities-starter19.gplc'}})
        self.assertEqual(row['status'], 'different')
        self.assertNotEqual(row['shipped_sha256'], row['rebuilt_sha256'])
        self.assertEqual(row['first_difference'], 4)  # the version field

    def test_missing_and_changed_inputs(self):
        run = next(r for r in m.RUNS if 'data/atlas.gatl' in r['outputs'])
        self.assertEqual(self.one(run)['status'], 'input-missing')
        for name in run['inputs']:
            (self.dir / name).write_bytes(b'not the archive')
        self.assertEqual(self.one(run)['status'], 'input-mismatch')

    def test_a_builder_error_is_a_failure_even_with_an_old_output_present(self):
        name = m.COUNTRIES
        (self.dir / name).write_bytes(b'not the archive')
        run = next(r for r in m.RUNS if name in r['inputs'])
        (self.dir / 'out').mkdir()
        for shipped, output in run['outputs'].items():
            (self.dir / 'out' / output).write_bytes((m.ROOT / shipped).read_bytes())
        # The pin given here accepts the file, so the builder itself must refuse it.
        row = self.one(run, pins={name: hashlib.sha256(b'not the archive').hexdigest()})
        self.assertEqual(row['status'], 'failed')
        self.assertIn('hash mismatch', row['detail'])

    def test_the_report_names_no_local_path(self):
        self.assertNotIn(str(self.dir), str(self.one(CITY)))

    def test_it_refuses_to_write_into_the_repository(self):
        with self.assertRaises(ValueError):
            m.reproduce(m.ROOT / 'data', [], [CITY])


if __name__ == '__main__':
    unittest.main()
