#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""Rebuild every shipped geographic artifact from its pinned inputs and compare the bytes.

    reproduce_packs.py OUT --sources DIR [--sources DIR ...] [--editions] [--report FILE]

Runs the production builders as they are, into OUT, and never writes to the repository. DIR is
searched (not recursively) for the source files by name. Nothing is downloaded. Each artifact gets
one status:

    identical       the rebuilt file has the shipped file's bytes
    different       it was built, and at least one byte differs
    failed          the builder stopped with an error
    input-missing   a source file is not in any DIR
    input-mismatch  a source file is there and its SHA-256 is not the pinned one

--editions also builds the three research editions (audit.py) into OUT/editions and compares each layer
with atlas/reports/editions.json. That is a weaker claim than the one about packs, and it is reported
apart: a layer's status is about its uncompressed records. "gzip" says whether the compressed copy
matches too, which depends on the zlib used and not on the atlas. Editions are research files that no
reader loads.

Exit status 0 only when every artifact is identical. The two elevation packs need h5py and NumPy
(requirements-research.lock.txt); the rest needs the standard library alone.
"""
import argparse
import hashlib
import importlib.util
import json
from pathlib import Path
import platform
import subprocess
import sys
import zlib

ROOT = Path(__file__).resolve().parents[2]
TOOLS = ROOT / 'tools'


def load(relative):
    spec = importlib.util.spec_from_file_location(Path(relative).stem, TOOLS / relative)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def digest(path):
    value = hashlib.sha256()
    with open(path, 'rb') as file:
        while block := file.read(1 << 20):
            value.update(block)
    return value.hexdigest()


def external_inputs():
    """File name -> pinned SHA-256, read from the builder that enforces the pin."""
    atlas = load('atlas-builder/build_atlas.py').SOURCES
    elevation = load('elevation-builder/build_elevation.py')
    return {
        'ne_110m_coastline.zip': atlas['coastline']['sha256'],
        'ne_110m_admin_0_boundary_lines_land.zip': atlas['borders']['sha256'],
        'ne_110m_admin_0_countries.zip': load('country-builder/build_countries.py').SOURCE_SHA,
        'ETOPO_2022_v1_60s_N90W180_surface.nc': elevation.SOURCE_SHA256,
        'ne_50m_lakes.zip': elevation.LAKES_SHA256,
        'Ecoregions2017.zip': load('landclass-builder/build_landclasses.py').SOURCE_SHA256,
    }


# One row per builder run: external inputs, repository inputs, outputs as (shipped file, name in
# the scratch folder), and the arguments. '{name}' is a source or output file; '@path' is a file in
# the repository.
COUNTRIES = 'ne_110m_admin_0_countries.zip'
ETOPO = 'ETOPO_2022_v1_60s_N90W180_surface.nc'
CITIES = 'data/wikidata-cities-large-20261102.json'
RUNS = [
    {'builder': 'atlas-builder/build_atlas.py',
     'inputs': ['ne_110m_coastline.zip', 'ne_110m_admin_0_boundary_lines_land.zip',
                'ne_50m_lakes.zip'],
     'outputs': {'data/atlas.gatl': 'atlas.gatl'},
     'args': ['{ne_110m_coastline.zip}', '{ne_110m_admin_0_boundary_lines_land.zip}', '{atlas.gatl}',
              '--lakes', '{ne_50m_lakes.zip}']},
    {'builder': 'country-builder/build_countries.py',
     'inputs': [COUNTRIES],
     'outputs': {'data/countries.gpol': 'countries.gpol',
                 'src/data/country_anchors.inc': 'country_anchors.inc',
                 'src/data/country_facts.inc': 'country_facts.inc',
                 'src/data/country_map_names.inc': 'country_map_names.inc'},
     'args': ['{%s}' % COUNTRIES, '{countries.gpol}', '--labels', '{country_anchors.inc}',
              '--facts', '@data/country-facts-review.json', '{country_facts.inc}',
              '--map-names', '@data/country-map-names.json', '{country_map_names.inc}']},
    {'builder': 'places-builder/build_places.py', 'inputs': [],
     'outputs': {'data/cities.gplc': 'cities.gplc'},
     'args': ['--large', '@' + CITIES, '{cities.gplc}']},
    {'builder': 'places-builder/build_places.py', 'inputs': [],
     'outputs': {'tests/data/cities-starter19.gplc': 'cities-starter19.gplc'},
     'args': ['@data/wikidata-cities-20261101.json', '{cities-starter19.gplc}']},
    {'builder': 'landclass-builder/build_landclasses.py', 'inputs': ['Ecoregions2017.zip'],
     'outputs': {'data/landclasses-1deg.ggrd': 'landclasses-1deg.ggrd'},
     'args': ['{Ecoregions2017.zip}', '{landclasses-1deg.ggrd}']},
    {'builder': 'elevation-builder/build_elevation.py', 'inputs': [ETOPO, 'ne_50m_lakes.zip'],
     'outputs': {'data/elevation-1deg.gelv': 'elevation-1deg.gelv'},
     'args': ['{%s}' % ETOPO, '{elevation-1deg.gelv}', '--lakes', '{ne_50m_lakes.zip}']},
    {'builder': 'elevation-builder/build_elevation.py', 'inputs': [ETOPO, 'ne_50m_lakes.zip'],
     'outputs': {'data/elevation-0.5deg.gelv': 'elevation-0.5deg.gelv'},
     'args': ['{%s}' % ETOPO, '{elevation-0.5deg.gelv}', '--cell-degrees', '0.5',
              '--lakes', '{ne_50m_lakes.zip}']},
]
PACK_SUFFIXES = {'.gatl', '.gpol', '.gplc', '.gelv', '.ggrd'}


def uncovered():
    """Packs in data/ that no run above builds. A new pack must be added here, not skipped."""
    built = {name for run in RUNS for name in run['outputs']}
    return sorted(str(p.relative_to(ROOT)) for p in (ROOT / 'data').iterdir()
                  if p.suffix in PACK_SUFFIXES and str(p.relative_to(ROOT)) not in built)


def find(name, folders):
    return next((Path(d) / name for d in folders if (Path(d) / name).is_file()), None)


def compare(shipped, rebuilt):
    old, new = shipped.read_bytes(), rebuilt.read_bytes()
    row = {'status': 'identical' if old == new else 'different',
           'shipped_bytes': len(old), 'shipped_sha256': hashlib.sha256(old).hexdigest(),
           'rebuilt_bytes': len(new), 'rebuilt_sha256': hashlib.sha256(new).hexdigest()}
    if old != new:
        row['first_difference'] = next((i for i, (a, b) in enumerate(zip(old, new)) if a != b),
                                       min(len(old), len(new)))
    return row


def reproduce(output, folders, runs=None, pins=None, python=sys.executable):
    output = Path(output).resolve()
    if output == ROOT or ROOT in output.parents:
        raise ValueError('write outside the repository')
    output.mkdir(parents=True, exist_ok=True)
    pins = external_inputs() if pins is None else pins
    checked = {}
    results = []
    for run in RUNS if runs is None else runs:
        problem = None
        for name in run['inputs']:
            if name not in checked:
                path = find(name, folders)
                checked[name] = (path, digest(path) if path else None)
            path, actual = checked[name]
            if path is None:
                problem = 'input-missing', name
            elif actual != pins[name]:
                problem = 'input-mismatch', '%s: %s, pinned %s' % (name, actual, pins[name])
            if problem:
                break
        # The report shows the command with file names only, so no local path is recorded.
        shown = ['python3', 'tools/' + run['builder']] + [a.strip('{}@') for a in run['args']]
        base = {'command': ' '.join(shown), 'inputs': {n: pins[n] for n in run['inputs']}}
        if problem is None:
            args = []
            for arg in run['args']:
                if arg.startswith('@'):
                    arg = str(ROOT / arg[1:])
                elif arg.startswith('{'):
                    name = arg[1:-1]
                    arg = str(checked[name][0].resolve() if name in checked else output / name)
                args.append(arg)
            for name in run['outputs'].values():
                (output / name).unlink(missing_ok=True)  # never compare a file from an earlier run
            done = subprocess.run([str(python), str(TOOLS / run['builder']), *args],
                                  capture_output=True, text=True, cwd=ROOT)
            if done.returncode:
                problem = 'failed', (done.stderr.strip().splitlines() or ['no message'])[-1]
        for shipped, name in run['outputs'].items():
            row = {'artifact': shipped, **base}
            if problem:
                row.update(status=problem[0], detail=problem[1])
            elif not (output / name).is_file():
                row.update(status='failed', detail='the builder wrote no file')
            else:
                row.update(compare(ROOT / shipped, output / name))
            results.append(row)
    return results


def reproduce_editions(output, folders):
    """Rebuild the research editions; one row per layer, compared with the committed report."""
    import audit
    cache = find('ne_10m_coastline.zip', folders)
    if cache is None:
        return [{'layer': 'all', 'status': 'input-missing', 'detail': 'the locked Natural Earth files'}]
    output = Path(output).resolve() / 'editions'
    output.mkdir(parents=True, exist_ok=True)
    audit.main(cache.parent, output)
    recorded = json.loads((ROOT / 'atlas/reports/editions.json').read_text())
    return compare_editions(recorded, json.loads((output / 'editions.json').read_text()))


def compare_editions(recorded, rebuilt):
    same = lambda a, b, key: 'identical' if b and a[key] == b[key] else 'different'
    rows = []
    for edition in sorted(recorded.keys() | rebuilt.keys()):
        old, new = (d.get(edition, {'layers': {}})['layers'] for d in (recorded, rebuilt))
        for layer in sorted(old.keys() | new.keys()):
            a, b = old.get(layer), new.get(layer)
            row = {'layer': edition + '/' + layer}
            if a is None or b is None:
                row.update(status='different', detail='not in the ' + ('report' if a is None else 'rebuild'))
            else:
                row.update(status=same(a, b, 'sha256'), gzip=same(a, b, 'gzip_sha256'),
                           sha256=b['sha256'])
            rows.append(row)
    return rows


def toolchain():
    versions = {'python': platform.python_version(), 'zlib': zlib.ZLIB_RUNTIME_VERSION,
                'machine': platform.machine(), 'system': platform.system()}
    for name in ('numpy', 'h5py'):
        try:
            versions[name] = __import__(name).__version__
        except ImportError:
            versions[name] = None
    return versions


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('output', type=Path, help='folder outside the repository')
    parser.add_argument('--sources', action='append', type=Path, default=[], metavar='DIR')
    parser.add_argument('--editions', action='store_true', help='also rebuild the research editions')
    parser.add_argument('--report', type=Path)
    args = parser.parse_args()
    missing = uncovered()
    if missing:
        raise SystemExit('no recipe for ' + ', '.join(missing))
    rows = reproduce(args.output, args.sources)
    for row in rows:
        print('%-15s %s%s' % (row['status'], row['artifact'],
                              '  (%s)' % row['detail'] if 'detail' in row else ''))
    result = {'schema': 1, 'toolchain': toolchain(), 'artifacts': rows}
    if args.editions:
        layers = result['edition_layers'] = reproduce_editions(args.output, args.sources)
        for row in layers:
            print('%-15s %s  (gzip %s)' % (row['status'], row['layer'],
                                           row.get('gzip', row.get('detail'))))
        rows = rows + layers
    if args.report:
        args.report.write_text(json.dumps(result, indent=2) + '\n')
    sys.exit(any(row['status'] != 'identical' for row in rows))
