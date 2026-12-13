#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""Report on a Classic timing build's log (#254), copied from the Mac to this machine.

    classic_timing_report.py LOG [--revision HASH] [--last]

LOG is PoodleEarth-timing.jsonl from beside the timing build, as a plain file or as the MacBinary
file a Fetch transfer may make of it. The log holds every launch since it was created; --last
reports only the most recent run. --revision names the build the session was meant to run (a
prefix of at least 7 hex digits); a run of any other build is inconclusive.

Prints a Markdown report that can be pasted into an issue comment. Each run is "complete" when
its lines run unbroken from a launch record to a clean-quit record, and "inconclusive" otherwise,
with the reasons. The log records what the program measured; it never says a test passed. A
value missing from a record is shown as "not measured".

Exit status: 0 if every reported run is complete, 1 if any is inconclusive, 2 if the file cannot
be read as a timing log at all.
"""
import argparse
import hashlib
import json
import struct
import sys
from pathlib import Path

LOG_VERSION = 1
KINDS = ('launch', 'settle', 'quit')
SETTLE_COLUMNS = (('t_ms', 't (s)'), ('settle_ms', 'settle ms'), ('copy_ms', 'copy ms'),
                  ('max_turn_ms', 'max turn ms'), ('max_step_ms', 'max step ms'),
                  ('bands', 'bands'), ('names', 'names'), ('cities', 'cities'),
                  ('pane_width', 'pane'), ('unknown_events', 'unknown events'))
NOT_MEASURED = 'not measured'


def crc16_xmodem(data):
    crc = 0
    for byte in data:
        crc ^= byte << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc


def unwrap(raw):
    """The data fork if `raw` is a MacBinary II/III file (header CRC checked), else `raw`.

    A log always starts with '{', so a leading zero byte cannot be log text."""
    if len(raw) < 128 or raw[0] != 0 or not 1 <= raw[1] <= 63 or raw[74] != 0:
        return raw, False
    if struct.unpack_from('>H', raw, 124)[0] != crc16_xmodem(raw[:124]):
        raise ValueError('looks like MacBinary but its header CRC does not match')
    size = struct.unpack_from('>I', raw, 83)[0]
    if 128 + size > len(raw):
        raise ValueError('MacBinary data fork is shorter than its header says')
    return raw[128:128 + size], True


def parse(raw):
    """Split the log into runs. Each run: {'run', 'records', 'problems'}.

    Lines may end in LF, CR or CR LF (a text-mode transfer may change them). A line that is not a
    whole JSON object is a problem of the run it falls in; the last line without an end-of-line is
    a truncated write."""
    runs = []
    orphans = []
    lines = raw.splitlines(keepends=True)
    for number, line in enumerate(lines, 1):
        body = line.rstrip(b'\r\n')
        if not body.strip():
            continue
        whole = line != body
        try:
            record = json.loads(body.decode('utf-8'))
            if not isinstance(record, dict):
                raise ValueError
        except ValueError:
            problem = (f'line {number} was cut off (the write did not finish)' if not whole
                       else f'line {number} is not a log record')
            (runs[-1]['problems'] if runs else orphans).append(problem)
            continue
        if not whole:
            # Parseable but unterminated: the program writes whole lines, so the copy was cut.
            problem = f'line {number} has no end-of-line (the file was cut off)'
            (runs[-1]['problems'] if runs else orphans).append(problem)
        run_id = record.get('run')
        if not runs or runs[-1]['run'] != run_id:
            runs.append({'run': run_id, 'records': [], 'problems': []})
        runs[-1]['records'].append((number, record))
    return runs, orphans


def check(run, revision=None):
    """Adds 'verdict' and the run's reasons; never PASS, only complete or inconclusive."""
    problems = run['problems']
    records = run['records']
    expected = 0
    for number, record in records:
        if record.get('v') != LOG_VERSION:
            problems.append(f'line {number} has log version {record.get("v")!r}, '
                            f'not {LOG_VERSION}')
        if record.get('kind') not in KINDS:
            problems.append(f'line {number} has unknown kind {record.get("kind")!r}')
        seq = record.get('seq')
        if seq != expected:
            problems.append(f'line {number} is record {seq!r}, expected {expected} '
                            '(records are missing)')
        expected = (seq if isinstance(seq, int) else expected) + 1
    kinds = [record.get('kind') for _, record in records]
    if not kinds or kinds[0] != 'launch':
        problems.append('no launch record at the start of the run')
    if 'launch' in kinds[1:]:
        problems.append('a second launch record inside the run')
    if 'quit' not in kinds:
        problems.append('no clean-quit record: the program crashed, was force-quit, '
                        'or was still running when the log was copied')
    elif kinds[-1] != 'quit':
        problems.append('records after the clean-quit record')
    quit_record = next((r for _, r in records if r.get('kind') == 'quit'), None)
    if quit_record and quit_record.get('dropped', 0):
        problems.append(f'the program dropped {quit_record["dropped"]} record(s) it could '
                        'not queue')
    launch = next((r for _, r in records if r.get('kind') == 'launch'), None)
    if revision and launch:
        built = str(launch.get('revision', ''))
        if not built.startswith(revision):
            problems.append(f'ran build {built[:12] or "(unknown)"}, not {revision}')
    run['launch'] = launch or {}
    run['settles'] = [r for _, r in records if r.get('kind') == 'settle']
    run['quit'] = quit_record
    run['verdict'] = 'inconclusive' if problems else 'complete'
    return run


def value(record, key):
    if key not in record:
        return NOT_MEASURED
    v = record[key]
    if key == 't_ms' and isinstance(v, int):
        return f'{v / 1000:.1f}'
    if key == 'pane_width':
        h = record.get('pane_height')
        return f'{v}×{h}' if h is not None else f'{v}×?'
    return str(v)


def system_version(launch):
    v = launch.get('system_version')
    if not isinstance(v, int) or v <= 0:
        return NOT_MEASURED
    # Gestalt 'sysv' is BCD: 0x0922 is 9.2.2.
    return f'{(v >> 8) & 0xFF:x}.{(v >> 4) & 0xF:x}.{v & 0xF:x}'


def describe_launch(launch):
    def field(key, fmt=str):
        return fmt(launch[key]) if key in launch else NOT_MEASURED
    screen = (f'{launch["screen_width"]}×{launch["screen_height"]}, '
              f'{launch.get("screen_depth", "?")}-bit'
              if 'screen_width' in launch and 'screen_height' in launch else NOT_MEASURED)
    pane = (f'{launch["pane_width"]}×{launch["pane_height"]}'
            if 'pane_width' in launch and 'pane_height' in launch else NOT_MEASURED)
    kb = lambda n: f'{n // 1024:,} KB'  # noqa: E731
    return [
        f'- Build: `{field("revision")}` (version {field("version")}, '
        f'timing build: {field("timing_build")})',
        f'- Mac OS {system_version(launch)}; screen {screen}; globe pane at launch {pane}',
        f'- Memory partition {field("partition_bytes", kb)}; free after start-up '
        f'{field("free_bytes", kb)}',
    ]


def report(runs, orphans, source, digest, unwrapped):
    out = ['## Classic timing log', '',
           f'File `{source}`, SHA-256 `{digest}`'
           + (' (data fork of a MacBinary file)' if unwrapped else '') + '.',
           f'{len(runs)} run(s). The log records what the program measured; '
           'it is not a pass or fail.', '']
    if orphans:
        out += ['Before the first run: ' + '; '.join(orphans) + '.', '']
    for run in runs:
        out.append(f'### Run `{run["run"]}`: {run["verdict"]}')
        out.append('')
        out += describe_launch(run['launch'])
        quit_record = run['quit']
        if quit_record:
            out.append(f'- Clean quit {value(quit_record, "t_ms")} s after launch; '
                       f'{value(quit_record, "settles")} settle(s) logged; '
                       f'{value(quit_record, "dropped")} record(s) dropped')
        else:
            out.append(f'- Clean quit: {NOT_MEASURED}')
        if run['problems']:
            out.append('- Inconclusive because: ' + '; '.join(run['problems']) + '.')
        out.append('')
        if run['settles']:
            out.append('| ' + ' | '.join(['#'] + [title for _, title in SETTLE_COLUMNS]) + ' |')
            out.append('|' + '---|' * (len(SETTLE_COLUMNS) + 1))
            for index, settle in enumerate(run['settles'], 1):
                cells = [str(index)] + [value(settle, key) for key, _ in SETTLE_COLUMNS]
                out.append('| ' + ' | '.join(cells) + ' |')
        else:
            out.append(f'Settles: {NOT_MEASURED}.')
        out.append('')
    return '\n'.join(out)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    parser.add_argument('log', type=Path)
    parser.add_argument('--revision', help='the build the session was meant to run')
    parser.add_argument('--last', action='store_true', help='report only the most recent run')
    args = parser.parse_args(argv)
    if args.revision is not None:
        revision = args.revision.lower()
        if len(revision) < 7 or any(c not in '0123456789abcdef' for c in revision):
            parser.error('--revision needs at least 7 hex digits')
        args.revision = revision
    try:
        raw = args.log.read_bytes()
        data, unwrapped = unwrap(raw)
    except (OSError, ValueError) as error:
        print(f'{args.log}: {error}', file=sys.stderr)
        return 2
    runs, orphans = parse(data)
    if not runs:
        print(f'{args.log}: no timing-log records', file=sys.stderr)
        return 2
    if args.last:
        runs = runs[-1:]
        orphans = []
    for run in runs:
        check(run, args.revision)
    print(report(runs, orphans, args.log.name, hashlib.sha256(raw).hexdigest(), unwrapped))
    return 0 if all(run['verdict'] == 'complete' for run in runs) and not orphans else 1


if __name__ == '__main__':
    sys.exit(main())
