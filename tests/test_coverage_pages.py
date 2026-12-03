# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
import importlib.util
import json
import tempfile
import unittest
from pathlib import Path

spec = importlib.util.spec_from_file_location('coverage_pages', Path(__file__).resolve().parents[1] / 'tools/coverage-pages.py')
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)


class CoveragePages(unittest.TestCase):
    def test_only_successful_main_push_can_publish(self):
        repo = 'jackwillis/poodle-earth'
        run = {'head_branch': 'main', 'event': 'push', 'status': 'completed',
               'conclusion': 'success', 'head_repository': {'full_name': repo},
               'path': '.github/workflows/checks.yml'}
        self.assertTrue(module.eligible_run(run, repo))
        for key, value in [('event', 'pull_request'), ('event', 'workflow_dispatch'),
                           ('head_branch', 'feature'), ('status', 'in_progress'),
                           ('conclusion', 'failure'), ('path', '.github/workflows/other.yml'),
                           ('head_repository', {'full_name': 'fork/poodle-earth'})]:
            self.assertFalse(module.eligible_run(dict(run, **{key: value}), repo))

    def test_unavailable_is_not_zero(self):
        with tempfile.TemporaryDirectory() as tmp:
            destination = Path(tmp) / 'published'
            module.publish(destination)
            self.assertIn('unavailable', (destination / 'badge.svg').read_text())
            self.assertNotIn('0.0%', (destination / 'badge.svg').read_text())

    def test_provenance_and_counts(self):
        with tempfile.TemporaryDirectory() as tmp:
            source, destination = Path(tmp) / 'source', Path(tmp) / 'published'
            source.mkdir()
            (source / 'build.txt').write_text('a' * 40 + '\nGCC host\n')
            summary = {'files': [{}], 'line_covered': 9, 'line_total': 10,
                       'branch_covered': 3, 'branch_total': 4}
            (source / 'summary.json').write_text(json.dumps(summary))
            (source / 'index.html').write_text('annotated report')
            url = 'https://github.com/jackwillis/poodle-earth/actions/runs/123'
            with self.assertRaises(ValueError):
                module.publish(destination, source, 'b' * 40, url)
            module.publish(destination, source, 'a' * 40, url)
            self.assertIn('90.0%', (destination / 'badge.svg').read_text())
            self.assertIn('75.0%', (destination / 'branches.svg').read_text())
            self.assertIn('a' * 40, (destination / 'index.html').read_text())
            summary['line_covered'] = 11
            (source / 'summary.json').write_text(json.dumps(summary))
            with self.assertRaises(ValueError):
                module.publish(destination, source, 'a' * 40, url)


if __name__ == '__main__':
    unittest.main()
