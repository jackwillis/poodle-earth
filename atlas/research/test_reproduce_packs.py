#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""Every status is reachable, and none of the failures reads as a reproduction. Stdlib only."""
import hashlib
from pathlib import Path
import tempfile
import unittest

import reproduce_packs as m

CITY = next(r for r in m.RUNS if 'data/cities.gplc' in r['outputs'])
STARTER = next(r for r in m.RUNS if 'tests/data/cities-starter19.gplc' in r['outputs'])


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
