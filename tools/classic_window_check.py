#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""Judges the picture in the window, from the logs of two builds that replayed windows.txt (#256).

    classic_window_check.py LOG --revision HASH --baseline LOG --baseline-revision HASH
                            --trace tests/classic-replay/windows.txt

LOG and HASH are the candidate's; the baseline is a build known to be right, with the same check in
it. Both hashes are whole, 40 digits. The last run of each log is judged. The program reads its own
window back as checksums (src/platform/common/window_check.hpp). The candidate is accepted if

  - both logs hold every reading the trace asks for, each at its own line, in order and at the
    right size, and no other: a scenario that is missing from both is still missing;
  - the reading can see the window: painting the globe over changed what was read;
  - what was covered came back, while nothing moved and while a drag was held still;
  - Find showed nothing before the render it owes (#421);
  - every picture is the same in both builds. That needs the same machine, screen depth and window.

Only the approved trace is judged, because without a scenario the verdict would claim too much.
There is no option to accept a known difference: a log cannot prove what drew it. The emulator's own
extra line is dealt with by classic_window_rehearsal.py, which runs the emulator itself.

It does not say that a picture is right, only that it is the same one: a mistake both builds make is
invisible. The window is read at a few moments, so a flicker between them, or a picture that comes
late but before the next wait, is invisible too. It says nothing about speed or about how motion
feels, and where the globe ended up is classic_timing_report.py --outcome's question.

Exit status: 0 accepted, 1 a picture differed, 2 no verdict.
"""
import argparse
import hashlib
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import classic_timing_report as timing  # noqa: E402

# tests/classic-replay/windows.txt with LF line ends. A change to the trace is a change to what an
# accepted build has shown, so it needs a new value here and a look at test_classic_window_check.py.
TRACE_SHA256 = '8006df8d5e76d9a1af4b34a0c40a6f97364dc2bca41c89922472cf3992db3740'
SIZE_BOX_ROW = 15  # from the bottom
FIELDS = {'line': int, 'read': bool, 'held': bool, 'owed': bool, 'width': int, 'rows': int,
          'sum': int, 'read_us': int}
COMPARED = ('damaged', 'uncovered', 'found')
SAME_MACHINE = ('system_version', 'screen_width', 'screen_height', 'screen_depth', 'pane_width',
                'pane_height')


class NoVerdict(Exception):
    pass


def approved_trace(path):
    trace = Path(path).read_bytes()
    text = trace.replace(b'\r\n', b'\n').replace(b'\r', b'\n')
    if hashlib.sha256(text).hexdigest() != TRACE_SHA256:
        raise NoVerdict(f'{path} is not the approved trace')
    return trace


def planned(trace, width, height):
    """The readings a replay of this trace must log: [(line, moment, held, width, rows)]."""
    out, held, pressed = [], False, False
    text = trace.replace(b'\r\n', b'\n').replace(b'\r', b'\n').decode('ascii')
    for number, line in enumerate(text.split('\n'), 1):
        words = line.split() or ['']
        if words[0] == 'down':
            pressed = True
        elif words[0] == 'move':
            held = pressed
        elif words[0] == 'up':
            held = pressed = False
        elif words[0] == 'resize':
            width, height = int(words[1]), int(words[2])
        moments = {'expose': ('covering', 'damaged', 'uncovered'), 'found': ('finding', 'found'),
                   'wait': ('settled',)}.get(words[0], ())
        out += [(number, moment, held, width, height) for moment in moments]
    return out + [(timing.FINAL_WAIT[0], 'settled', False, width, height)]


def describe(reading):
    line, moment, held, width, rows = reading
    where = f'line {line}' if line else 'the final wait'
    return f'{where}, {moment}, {width}x{rows}{", drag held" if held else ""}'


def load(path, trace, revision):
    """The last run of a log, or NoVerdict if it lacks any planned reading."""
    if not re.fullmatch('[0-9a-f]{40}', revision):
        raise NoVerdict(f'{revision!r} is not a whole revision (40 hex digits)')
    try:
        runs, _ = timing.parse(timing.unwrap(Path(path).read_bytes())[0])
    except (OSError, ValueError) as error:
        raise NoVerdict(f'{path}: {error}') from error
    if not runs:
        raise NoVerdict(f'{path}: no timing-log records')
    run = timing.check(runs[-1], revision, trace)
    if run['verdict'] != 'complete':
        raise NoVerdict(f'{path}: the run is inconclusive: ' + '; '.join(run['problems']))
    if run['replay'].get('window_check') is not True:
        raise NoVerdict(f'{path}: the program did not check its window')
    size = run['launch'].get('pane_width'), run['launch'].get('pane_height')
    if any(type(side) is not int for side in size):
        raise NoVerdict(f'{path}: the log does not say how large the globe was')
    run['windows'] = windows = [r for _, r in run['records'] if r.get('kind') == 'window']
    plan = planned(trace, *size)
    for number, record in enumerate(windows, 1):
        for key, kind in FIELDS.items():
            if type(record.get(key)) is not kind:
                raise NoVerdict(f'{path}: window record {number} has no usable {key}')
    logged = [(r['line'], r.get('moment'), r['held'], r['width'], r['rows']) for r in windows]
    for number in range(max(len(plan), len(logged))):
        want = plan[number] if number < len(plan) else None
        got = logged[number] if number < len(logged) else None
        if want != got:
            raise NoVerdict(f'{path}: window record {number + 1} should be '
                            f'{describe(want) if want else "absent"}, and is '
                            f'{describe(got) if got else "absent"}')
    for record in windows:
        where = f'{path}: line {record["line"]}, {record["moment"]}'
        if not record['read']:
            raise NoVerdict(f'{where}: the window could not be read')
        if record['moment'] in COMPARED and any(
                type(record.get(key)) is not int for key in ('changed', 'first', 'last')):
            raise NoVerdict(f'{where}: no comparison with the reading before')
        if record['moment'] == 'found' and not record['owed']:
            raise NoVerdict(f'{where}: no render was owed, so this Find cannot show the fault')
    return run


def only_size_box_line(record):
    return (record['moment'] == 'uncovered' and record['changed'] == 1 and
            record['first'] == record['last'] == record['rows'] - SIZE_BOX_ROW)


def judge(run, baseline, emulator=False):
    """[(what must hold, readings, [what went wrong], [what was accepted])]. `emulator` is for a
    caller that ran the emulator itself: it accepts the size box line Systemless draws."""
    of = lambda moment, held=None: [  # noqa: E731
        r for r in run['windows'] if r['moment'] == moment and held in (None, r['held'])]
    blind = [f'line {r["line"]}: painting the globe over changed {r["changed"]} of {r["rows"]} rows'
             for r in of('damaged') if r['changed'] * 10 < r['rows'] * 9]
    checks = [('the reading sees the window', len(of('damaged')), blind, [])]
    for name, records in (('covered while still, came back', of('uncovered', False)),
                          ('covered during a held drag, came back', of('uncovered', True)),
                          ('Find showed nothing early', of('found'))):
        wrong, accepted = [], []
        for r in records:
            if r['changed'] == 0:
                continue
            if only_size_box_line(r):
                note = f'line {r["line"]}: the row of the size box line'
                (accepted if emulator else wrong).append(note)
            else:
                wrong.append(f'line {r["line"]}: {r["changed"]} of {r["rows"]} rows differ, '
                             f'{r["first"]} to {r["last"]}')
        checks.append((name, len(records), wrong, accepted))
    different = [f'line {a["line"]}, {a["moment"]}'
                 for a, b in zip(run['windows'], baseline['windows']) if a['sum'] != b['sum']]
    checks.append(('same picture as the baseline', len(run['windows']), different, []))
    return checks


def comparable(run, baseline):
    ours, theirs = run['launch'], baseline['launch']
    if ours.get('revision') == theirs.get('revision'):
        raise NoVerdict('both logs are of the same revision: that compares a build with itself')
    for key in SAME_MACHINE:
        if ours.get(key) is None or ours.get(key) != theirs.get(key):
            raise NoVerdict(f'the two runs cannot be compared: {key} is {ours.get(key)} and '
                            f'{theirs.get(key)}')


def verdict(log, revision, baseline_log, baseline_revision, trace_path, emulator=False):
    """Prints the report and returns the exit status."""
    try:
        trace = approved_trace(trace_path)
        run = load(log, trace, revision)
        baseline = load(baseline_log, trace, baseline_revision)
        comparable(run, baseline)
    except (OSError, NoVerdict) as error:
        print(f'no verdict: {error}')
        return 2
    checks = judge(run, baseline, emulator)
    print(f'candidate {revision}\nbaseline  {baseline_revision}\n'
          f'{"Systemless emulator, not Mac OS" if emulator else "Mac OS"} '
          f'{timing.system_version(run["launch"])}; every planned reading is in both logs')
    for name, count, wrong, accepted in checks:
        print(f'{"DIFFERS" if wrong else "ok"}: {name} ({count})')
        for text in wrong:
            print(f'    {text}')
        for text in accepted:
            print(f'    accepted in the emulator only, {text}')
    status = int(any(wrong for _, _, wrong, _ in checks))
    print('a picture differs' if status else
          'accepted in the emulator; not evidence about Mac OS' if emulator else 'accepted')
    return status


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    parser.add_argument('log', type=Path)
    parser.add_argument('--revision', type=str.lower, required=True)
    parser.add_argument('--baseline', type=Path, required=True, help="the other build's log")
    parser.add_argument('--baseline-revision', type=str.lower, required=True)
    parser.add_argument('--trace', type=Path, required=True)
    args = parser.parse_args(argv)
    return verdict(args.log, args.revision, args.baseline, args.baseline_revision, args.trace)


if __name__ == '__main__':
    sys.exit(main())
