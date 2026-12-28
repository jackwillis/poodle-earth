#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""Report on a Classic timing build's log (#254), copied from the Mac to this machine.

    classic_timing_report.py LOG [--revision HASH] [--trace FILE [--outcome PROGRAM]] [--last]

LOG is PoodleEarth-timing.jsonl from beside the timing build, as a plain file or as the MacBinary
file a Fetch transfer may make of it. The log holds every launch since it was created; --last
reports only the most recent run. --revision names the build the session was meant to run (a
prefix of at least 7 hex digits); a run of any other build is inconclusive. --trace names the
trace the session was meant to replay (#381); a run that did not replay exactly that file, to the
end, is inconclusive. --outcome names the host build's replay_outcome, which works out where that
trace should leave a globe of the logged size; the report then says at which waits the program was
somewhere else, or had something else selected.

Prints a Markdown report that can be pasted into an issue comment. Each run is "complete" when
its lines run unbroken from a launch record to a clean-quit record, and "inconclusive" otherwise,
with the reasons. A run that started a trace replay must also have sent every message, settled at
every wait and ended the replay by itself, and with --trace its steps and waits must be the file's
own. Values the program cannot write (negative numbers, time running backwards) are damage and make
any run inconclusive. The log records what the program measured; it never says
a test passed: a complete replay does not show that the pixels on the screen were right, and
neither does the expected outcome. A
value missing from a record is shown as "not measured".

Exit status: 0 if every reported run is complete and, with --outcome, ended every wait where it
should; 1 if not; 2 if the file cannot be read as a timing log at all.
"""
import argparse
import hashlib
import json
import struct
import subprocess
import sys
import zlib
from pathlib import Path

LOG_VERSION = 1
KINDS = ('launch', 'replay', 'settle', 'drag', 'wait', 'replay_end', 'quit')
SETTLE_COLUMNS = (('t_ms', 't (s)'), ('settle_ms', 'settle ms'), ('copy_ms', 'copy ms'),
                  ('max_turn_ms', 'max turn ms'), ('max_step_ms', 'max step ms'),
                  ('bands', 'bands'), ('names', 'names'), ('cities', 'cities'),
                  ('pane_width', 'pane'), ('unknown_events', 'unknown events'))
WAIT_COLUMNS = (('wait', 'wait'), ('line', 'trace line'), ('outcome', 'outcome'),
                ('waited_ms', 'waited ms'), ('timeout_ms', 'timeout ms'),
                ('generation', 'generation'))
DRAG_COLUMNS = (('t_ms', 't (s)'), ('country_names', 'country names'), ('cadence', 'cadence'),
                ('frames', 'frames'), ('frame_us', 'mean frame ms'),
                ('frame_max_us', 'longest frame ms'), ('name_frames', 'frames with names'),
                ('selections', 'selections'), ('place_us', 'placing ms'), ('draw_us', 'drawing ms'))
NOT_MEASURED = 'not measured'
STATE_TOLERANCE = 1e-5  # states have six decimals, and processors round differently
FINAL_WAIT = (0, 120000)  # the line and timeout of the wait that ends every replay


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


def trace_identity(raw):
    """(size, CRC-32) of a trace as the Classic program logs them: after CR and CR LF become LF."""
    text = raw.replace(b'\r\n', b'\n').replace(b'\r', b'\n')
    return len(text), zlib.crc32(text)


def trace_steps(raw):
    """(messages, [(line, timeout_ms) of each wait]) the Classic program plans for a valid trace: a
    `names` line counts as a message, and a final wait is added."""
    messages, waits = 0, []
    text = raw.replace(b'\r\n', b'\n').replace(b'\r', b'\n')
    for number, line in enumerate(text.split(b'\n'), 1):
        words = line.split()
        if not words or words[0].startswith(b'#'):
            continue
        if words[0] == b'wait':
            waits.append((number, int(words[2])))
        else:
            messages += 1
    return messages, waits + [FINAL_WAIT]


def check_waits(waits):
    """Contradictions among a run's wait records, whatever trace it replayed."""
    problems = []
    for number, wait in enumerate(waits, 1):
        if wait.get('wait') != number:
            problems.append(f'wait record {number} is numbered {wait.get("wait")}')
        waited, timeout = wait.get('waited_ms'), wait.get('timeout_ms')
        if type(waited) is not int or type(timeout) is not int:
            problems.append(f'wait record {number} does not say how long it waited')
        elif (waited <= timeout) != (wait.get('outcome') == 'settled'):
            problems.append(f'wait record {number} says {wait.get("outcome")} after {waited} of '
                            f'{timeout} ms')
    return problems


def check_replay(records, trace=None):
    """The reasons a run's trace replay, if it had one, is not complete evidence. `trace` is the
    content of the file it was meant to replay."""
    problems = []
    of = lambda kind: [r for _, r in records if r.get('kind') == kind]  # noqa: E731
    replays, waits, ends = of('replay'), of('wait'), of('replay_end')
    if len(replays) > 1 or len(ends) > 1:
        problems.append('more than one replay in the run')
    replay = replays[0] if replays else {}
    status = replay.get('status')
    if status in (None, 'no-trace'):
        if waits or ends:
            problems.append('replay records without a replayed trace')
        if trace is not None:
            problems.append('no trace was replayed: the program found no trace file beside it'
                            if status else 'no trace was replayed: the log has no replay record')
        return problems
    if status != 'ready':
        where = f' at line {replay["line"]}' if replay.get('line') else ''
        problems.append(f'the program refused the trace ({status}{where}); nothing was replayed')
        return problems
    problems += check_waits(waits)
    if trace is not None:
        if (replay.get('bytes'), replay.get('crc32')) != trace_identity(trace):
            problems.append('the replayed trace is not the file given with --trace')
        else:
            messages, lines = trace_steps(trace)
            if (replay.get('messages'), replay.get('waits')) != (messages, len(lines)):
                problems.append(f'the file has {messages} message(s) and {len(lines)} wait(s), but '
                                f'the program counted {replay.get("messages")} and '
                                f'{replay.get("waits")}')
            logged = [(wait.get('line'), wait.get('timeout_ms')) for wait in waits]
            if logged != lines[:len(logged)]:
                problems.append("the wait records do not follow the file's wait lines")
    if not ends:
        problems.append('no replay-end record: the replay did not finish')
        return problems
    end = ends[0]
    if end.get('outcome') != 'completed':
        problems.append(f'the replay ended early: {end.get("outcome", NOT_MEASURED)}')
    for wait in waits:
        if wait.get('outcome') != 'settled':
            problems.append(f'wait {wait.get("wait")} did not settle: '
                            f'{wait.get("outcome", NOT_MEASURED)}')
    planned = replay.get('messages'), replay.get('waits')
    settled = sum(wait.get('outcome') == 'settled' for wait in waits)
    if None in planned:
        problems.append('the replay record does not say how many steps the trace has')
    elif planned != (end.get('messages'), end.get('waits')) or planned[1] != settled:
        problems.append(f'the trace has {planned[0]} message(s) and {planned[1]} wait(s), but '
                        f'{end.get("messages")} and {end.get("waits")} were done and '
                        f'{settled} settled wait(s) were logged')
    kinds = [r.get('kind') for _, r in records]
    order = [kinds.index('replay'), *(i for i, k in enumerate(kinds) if k == 'wait'),
             kinds.index('replay_end')]
    if order != sorted(order):
        problems.append('the replay records are out of order')
    return problems


def check(run, revision=None, trace=None):
    """Adds 'verdict' and the run's reasons; never PASS, only complete or inconclusive."""
    problems = run['problems']
    records = run['records']
    expected = clock = 0
    for number, record in records:
        for key, v in record.items():
            if isinstance(v, float) or (isinstance(v, int) and v < 0):
                problems.append(f'line {number} has an impossible {key}: {v}')
        t_ms = record.get('t_ms', clock)
        if isinstance(t_ms, int):
            if t_ms < clock:
                problems.append(f'line {number} is timed before the record above it')
            clock = t_ms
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
    if kinds.count('quit') > 1:
        problems.append('more than one clean-quit record')
    quit_record = next((r for _, r in records if r.get('kind') == 'quit'), None)
    if quit_record and quit_record.get('dropped', 0):
        problems.append(f'the program dropped {quit_record["dropped"]} record(s) it could '
                        'not queue')
    settles = sum(kind == 'settle' for kind in kinds)
    if quit_record and quit_record.get('settles', settles) != settles:
        problems.append(f'the program counted {quit_record["settles"]} settle(s) but the log has '
                        f'{settles}')
    drags = sum(kind == 'drag' for kind in kinds)
    if quit_record and quit_record.get('drags', 0) != drags:
        problems.append(f'the program counted {quit_record.get("drags", 0)} drag(s) but the log has '
                        f'{drags}')
    launch = next((r for _, r in records if r.get('kind') == 'launch'), None)
    if launch and launch.get('timing_build', True) is not True:
        problems.append('the launch record says it is not a timing build')
    if revision and launch:
        built = str(launch.get('revision', ''))
        if not built.startswith(revision):
            problems.append(f'ran build {built[:12] or "(unknown)"}, not {revision}')
    problems += check_replay(records, trace)
    run['launch'] = launch or {}
    run['replay'] = next((r for _, r in records if r.get('kind') == 'replay'), {})
    run['waits'] = [r for _, r in records if r.get('kind') == 'wait']
    run['settles'] = [r for _, r in records if r.get('kind') == 'settle']
    run['drags'] = [r for _, r in records if r.get('kind') == 'drag']
    run['quit'] = quit_record
    run['verdict'] = 'inconclusive' if problems else 'complete'
    return run


def expected_outcome(program, trace, width, height):
    """The state (src/platform/common/model_state.hpp) and selected name at each wait of the trace
    file, from the host program."""
    done = subprocess.run([str(program), str(trace), str(width), str(height)],
                          capture_output=True, text=True, check=True)
    return [json.loads(line) for line in done.stdout.splitlines()]


def state_differences(expected, actual):
    """What differs between two states, as 'expected X, got Y' for each part; [] if nothing."""
    def parts(state):
        found, key = {}, None
        for word in state.split():
            if word in ('facing', 'up', 'radius', 'selected', 'look', 'graticule', 'borders'):
                key = word
                found[key] = []
            elif key is not None:
                found[key].append(word)
        return found

    def same(key, a, b):
        if key not in ('facing', 'up', 'radius'):
            return a == b
        try:
            pairs = [(float(x), float(y)) for x, y in zip(a, b)]
        except ValueError:
            return False
        return len(a) == len(b) and all(abs(x - y) <= STATE_TOLERANCE * max(1, abs(x))
                                        for x, y in pairs)
    want, got = parts(expected), parts(actual)
    out = []
    for key in [*want, *(k for k in got if k not in want)]:
        if key not in want or key not in got or not same(key, want[key], got[key]):
            show = [' '.join(side[key]) if key in side else 'nothing' for side in (want, got)]
            out.append(f'{key}: expected {show[0]}, got {show[1]}')
    return out


def check_outcome(run, program, trace):
    """Compares each logged wait with where the trace should have left the program."""
    launch, waits = run['launch'], run['waits']
    if not isinstance(launch.get('pane_width'), int) or \
            not isinstance(launch.get('pane_height'), int):
        return ['the log does not say how large the globe was']
    expected = expected_outcome(program, trace, launch['pane_width'], launch['pane_height'])
    problems = []
    if len(waits) != len(expected):
        problems.append(f'{len(waits)} wait(s) logged, {len(expected)} expected')
    for wait, want in zip(waits, expected):
        if 'state' not in wait:
            problems.append(f'wait {want["wait"]}: state {NOT_MEASURED}')
            continue
        name = f' ({want["name"]})' if want['name'] else ''
        problems += [f'wait {want["wait"]}{name}: {difference}'
                     for difference in state_differences(want['state'], wait['state'])]
    return problems


def value(record, key):
    if key not in record:
        return NOT_MEASURED
    v = record[key]
    if key == 't_ms' and isinstance(v, int):
        return f'{v / 1000:.1f}'
    if key == 'country_names':
        return 'on' if v else 'off'
    if key == 'frame_us':
        frames = record.get('frames')
        return f'{v / frames / 1000:.2f}' if frames else NOT_MEASURED
    if key.endswith('_us') and isinstance(v, int):
        return f'{v / 1000:.2f}'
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


def describe_replay(run):
    replay = run['replay']
    if replay.get('status') in (None, 'no-trace'):
        return []
    crc = replay.get('crc32')
    out = [f'- Trace replay: {replay["status"]}, {value(replay, "bytes")} bytes, CRC-32 '
           f'{NOT_MEASURED if crc is None else f"`{crc:08x}`"}, {value(replay, "messages")} '
           f'message(s), {value(replay, "waits")} wait(s) with the final one']
    if run['waits']:
        out += ['', '| ' + ' | '.join(title for _, title in WAIT_COLUMNS) + ' |',
                '|' + '---|' * len(WAIT_COLUMNS)]
        for wait in run['waits']:
            cells = ['final' if key == 'line' and wait.get(key) == 0 else value(wait, key)
                     for key, _ in WAIT_COLUMNS]
            out.append('| ' + ' | '.join(cells) + ' |')
    return out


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
        out += describe_replay(run)
        if run.get('outcome') is not None:
            out += ['', '- Outcome: ' + ('**differs**. ' + '; '.join(run['outcome']) if run['outcome']
                                         else 'as expected at every wait') + '.']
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
        if run['drags']:
            out += ['Drags (placing and drawing are totals for the whole drag):', '',
                    '| ' + ' | '.join(['#'] + [title for _, title in DRAG_COLUMNS]) + ' |',
                    '|' + '---|' * (len(DRAG_COLUMNS) + 1)]
            for index, drag in enumerate(run['drags'], 1):
                cells = [str(index)] + [value(drag, key) for key, _ in DRAG_COLUMNS]
                out.append('| ' + ' | '.join(cells) + ' |')
            out.append('')
    return '\n'.join(out)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    parser.add_argument('log', type=Path)
    parser.add_argument('--revision', help='the build the session was meant to run')
    parser.add_argument('--trace', type=Path, help='the trace the session was meant to replay')
    parser.add_argument('--outcome', type=Path, metavar='PROGRAM',
                        help='the host replay_outcome program; needs --trace')
    parser.add_argument('--last', action='store_true', help='report only the most recent run')
    args = parser.parse_args(argv)
    if args.revision is not None:
        revision = args.revision.lower()
        if len(revision) < 7 or any(c not in '0123456789abcdef' for c in revision):
            parser.error('--revision needs at least 7 hex digits')
        args.revision = revision
    if args.outcome is not None and args.trace is None:
        parser.error('--outcome needs --trace')
    trace = None
    if args.trace is not None:
        try:
            trace = args.trace.read_bytes()
        except OSError as error:
            print(f'{args.trace}: {error}', file=sys.stderr)
            return 2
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
        check(run, args.revision, trace)
        if args.outcome is not None:
            try:
                run['outcome'] = check_outcome(run, args.outcome, args.trace)
            except (OSError, ValueError, subprocess.CalledProcessError) as error:
                print(f'{args.outcome}: {error}', file=sys.stderr)
                return 2
    print(report(runs, orphans, args.log.name, hashlib.sha256(raw).hexdigest(), unwrapped))
    good = all(run['verdict'] == 'complete' and not run.get('outcome') for run in runs)
    return 0 if good and not orphans else 1


if __name__ == '__main__':
    sys.exit(main())
