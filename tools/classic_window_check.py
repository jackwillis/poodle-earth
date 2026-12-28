#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""Judges the picture in the window, from the log of a replay that checked it (#256, #267).

    classic_window_check.py LOG --trace tests/classic-replay/windows.txt [--revision HASH]
                            [--baseline LOG [--baseline-revision HASH]] [--size-box-line]

The program reads its own window back as checksums (src/platform/common/window_check.hpp). On the
last run in the log this says whether

  - the reading can see the window: painting the globe over changed what was read;
  - what was covered came back, while nothing moved and while a drag was held still;
  - Find showed nothing before the render it owes (#421).

With --baseline, a log of another build, it also says whether every picture was the same in both.
That needs the same trace on the same machine, screen depth and window.

It does not say that a picture is right, only that it is the same one: a mistake both builds make is
invisible. It says nothing about speed or about how motion feels, and where the globe ended up is
classic_timing_report.py --outcome's question.

--size-box-line accepts a difference in exactly the row of the size box's line, 15 from the bottom,
and says so. Systemless 0.146.0 to 0.149.0 draws that line whatever the application does. Never use
it for a Mac: there the line is a defect (#415).

Exit status: 0 every check held, 1 a picture differed, 2 no verdict.
"""
import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import classic_timing_report as timing  # noqa: E402

SIZE_BOX_ROW = 15
COMPARED = {'damaged': 'covering', 'uncovered': 'covering', 'found': 'finding'}
FIELDS = {'read': bool, 'held': bool, 'rows': int, 'sum': int, 'read_us': int}
SAME_MACHINE = ('system_version', 'screen_width', 'screen_height', 'screen_depth', 'pane_width',
                'pane_height')


class NoVerdict(Exception):
    pass


def load(path, trace, revision):
    """The last run of a log, or NoVerdict: a run that is not complete proves nothing."""
    try:
        runs, _ = timing.parse(timing.unwrap(path.read_bytes())[0])
    except (OSError, ValueError) as error:
        raise NoVerdict(f'{path}: {error}') from error
    if not runs:
        raise NoVerdict(f'{path}: no timing-log records')
    run = timing.check(runs[-1], revision, trace)
    if run['verdict'] != 'complete':
        raise NoVerdict(f'{path}: the run is inconclusive: ' + '; '.join(run['problems']))
    if not run['replay'].get('window_check'):
        raise NoVerdict(f'{path}: the trace did not ask for the window check')
    run['windows'] = windows = [r for _, r in run['records'] if r.get('kind') == 'window']
    latest = None
    for number, record in enumerate(windows, 1):
        moment = record.get('moment')
        for key, kind in FIELDS.items():
            if type(record.get(key)) is not kind:
                raise NoVerdict(f'{path}: window record {number} has no usable {key}')
        if not record['read'] or record['rows'] == 0:
            raise NoVerdict(f'{path}: window record {number} ({moment}) could not be read')
        if moment in COMPARED:
            if latest != COMPARED[moment] or type(record.get('changed')) is not int:
                raise NoVerdict(f'{path}: window record {number} ({moment}) has no pair')
        elif moment in ('covering', 'finding', 'settled'):
            latest = moment
        else:
            raise NoVerdict(f'{path}: window record {number} has unknown moment {moment!r}')
    settled = sum(r['moment'] == 'settled' for r in windows)
    if settled != len(run['waits']):
        raise NoVerdict(f'{path}: {len(run["waits"])} waits, but {settled} settled pictures')
    for moment, before in (('uncovered', 'covering'), ('damaged', 'covering')):
        if sum(r['moment'] == moment for r in windows) != sum(
                r['moment'] == before for r in windows):
            raise NoVerdict(f'{path}: a covered window has no {moment} record')
    return run


def only_size_box_line(record):
    return (record['changed'] == 1 and record['first'] == record['last'] ==
            record['rows'] - SIZE_BOX_ROW)


def judge(run, size_box_line):
    """[(name, count, [what went wrong], [what was accepted])]"""
    of = lambda *moments: [r for r in run['windows'] if r['moment'] in moments]  # noqa: E731
    where = lambda r: f'at {r["t_ms"] / 1000:.1f} s'  # noqa: E731
    blind = [f'{where(r)}: painting the globe over changed {r["changed"]} of {r["rows"]} rows'
             for r in of('damaged') if r['changed'] * 10 < r['rows'] * 9]
    checks = [('the reading sees the window', len(of('damaged')), blind, [])]
    for held, name in ((False, 'covered while still, came back'),
                       (True, 'covered during a held drag, came back')):
        records = [r for r in of('uncovered') if r['held'] == held]
        checks.append((name, len(records), records))
    checks.append(('Find showed nothing early', len(of('found')), of('found')))
    out = [checks[0]]
    for name, count, records in checks[1:]:
        wrong, accepted = [], []
        for r in records:
            if r['changed'] == 0:
                continue
            text = (f'{where(r)}: {r["changed"]} of {r["rows"]} rows differ, '
                    f'{r["first"]} to {r["last"]}')
            is_line = r['moment'] == 'uncovered' and only_size_box_line(r)
            if is_line and size_box_line:
                accepted.append(f'{where(r)}: the size box line')
            else:
                wrong.append(text + (' (the size box line)' if is_line else ''))
        out.append((name, count, wrong, accepted))
    return out


def compare(run, baseline):
    """Whether two runs showed the same pictures: ([differences], count)."""
    for key in SAME_MACHINE:
        ours, theirs = run['launch'].get(key), baseline['launch'].get(key)
        if ours is None or ours != theirs:
            raise NoVerdict(f'the two runs cannot be compared: {key} is {ours} and {theirs}')
    ours, theirs = run['windows'], baseline['windows']
    if [r['moment'] for r in ours] != [r['moment'] for r in theirs]:
        raise NoVerdict('the two runs cannot be compared: they read the window at other moments')
    return [f'picture {n} ({a["moment"]}, at {a["t_ms"] / 1000:.1f} s)'
            for n, (a, b) in enumerate(zip(ours, theirs), 1)
            if (a['sum'], a['rows']) != (b['sum'], b['rows'])], len(ours)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    parser.add_argument('log', type=Path)
    parser.add_argument('--trace', type=Path, required=True)
    parser.add_argument('--revision', type=str.lower)
    parser.add_argument('--baseline', type=Path, help="another build's log of the same trace")
    parser.add_argument('--baseline-revision', type=str.lower)
    parser.add_argument('--size-box-line', action='store_true',
                        help='accept the line the Systemless emulator draws; never for a Mac')
    args = parser.parse_args(argv)
    if args.baseline_revision and not args.baseline:
        parser.error('--baseline-revision needs --baseline')
    try:
        trace = args.trace.read_bytes()
        run = load(args.log, trace, args.revision)
        checks = judge(run, args.size_box_line)
        if args.baseline:
            baseline = load(args.baseline, trace, args.baseline_revision)
            different, count = compare(run, baseline)
            checks.append((f'same as build {str(baseline["launch"].get("revision"))[:7]}', count,
                           different, []))
    except (OSError, NoVerdict) as error:
        print(f'no verdict: {error}')
        return 2
    print(f'build {str(run["launch"].get("revision"))[:7]}, Mac OS '
          f'{timing.system_version(run["launch"])}, {len(run["windows"])} pictures, reading took '
          f'{sum(r["read_us"] for r in run["windows"]) / 1e6:.1f} s')
    status = 0
    for name, count, wrong, accepted in checks:
        if count == 0:
            word, status = 'NOT MEASURED', status or 2
        elif wrong:
            word, status = 'DIFFERS', 1
        else:
            word = 'ok'
        print(f'{word}: {name} ({count})')
        for text in wrong:
            print(f'    {text}')
        for text in accepted:
            print(f'    accepted, {text}')
    return status


if __name__ == '__main__':
    sys.exit(main())
