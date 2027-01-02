#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""The host report on a Classic timing log (#254): complete, truncated and missing-clean-quit logs,
and the other ways a log can fall short of complete.

    test_classic_timing_report.py [TEST_TIMING_LOG [TEST_TRACE_REPLAY]]

With the path of the test_timing_log program, the complete log is the one the Classic code's own
formatter writes (its --emit output); without it, a copy of that log kept here. With the path of
test_trace_replay too, the replay logs (#381) come from that program's --emit sessions.
"""
import contextlib
import io
import json
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import classic_timing_report as report  # noqa: E402

REVISION = '0123456789abcdef0123456789abcdef01234567'


def line(seq, kind, run='1797163200-00a1b2c3', **fields):
    return json.dumps({'v': 1, 'run': run, 'seq': seq, 'kind': kind, **fields},
                      separators=(',', ':')) + '\n'


def session(run='1797163200-00a1b2c3', settles=2, quit=True, **launch_extra):
    launch = dict(revision=REVISION, version='0.1.4', timing_build=True, system_version=0x0922,
                  screen_width=1024, screen_height=768, screen_depth=16, pane_width=840,
                  pane_height=700, partition_bytes=12 << 20, free_bytes=3 << 20)
    launch.update(launch_extra)
    text = line(0, 'launch', run, **launch)
    for i in range(settles):
        text += line(1 + i, 'settle', run, t_ms=4000 + 9000 * i, settle_ms=2100 + i, copy_ms=300,
                     max_turn_ms=41, max_step_ms=17, bands=88, names=14, cities=9,
                     pane_width=840, pane_height=700, unknown_events=0)
    if quit:
        text += line(1 + settles, 'quit', run, t_ms=30000, settles=settles, dropped=0)
    return text.encode()


def run(raw, *args):
    """(exit status, stdout, stderr) of the report on a file holding `raw`."""
    with tempfile.TemporaryDirectory() as temp:
        path = Path(temp) / 'PoodleEarth-timing.jsonl'
        path.write_bytes(raw)
        out, err = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            try:
                status = report.main([str(path), *args])
            except SystemExit as exit_:  # argparse usage errors
                status = exit_.code
        return status, out.getvalue(), err.getvalue()


def macbinary(data, name=b'PoodleEarth-timing.jsonl'):
    header = bytearray(128)
    header[1] = len(name)
    header[2:2 + len(name)] = name
    header[65:73] = b'TEXTttxt'
    struct.pack_into('>II', header, 83, len(data), 0)
    header[122:124] = b'\x81\x81'  # MacBinary II writer and minimum reader versions
    struct.pack_into('>H', header, 124, report.crc16_xmodem(bytes(header[:124])))
    return bytes(header) + data + b'\0' * ((-len(data)) % 128)


def expect(raw, status, *phrases, args=(), absent=()):
    got, out, err = run(raw, *args)
    text = out + err
    assert got == status, (status, got, text)
    for phrase in phrases:
        assert phrase in text, (phrase, text)
    for phrase in absent:
        assert phrase not in text, (phrase, text)
    return text


def replay_logs(program):
    """Replay sessions written by the Classic log code, and ways to damage a good one."""
    def emit(name):
        return subprocess.run([program, '--emit', name], check=True, capture_output=True).stdout

    with tempfile.TemporaryDirectory() as temp:
        trace = Path(temp) / 'trace.txt'
        trace.write_bytes(emit('trace'))
        given = ('--trace', str(trace))
        good = emit('complete')
        for args in ((), given):
            expect(good, 0, ': complete', 'Trace replay: ready', '5 message(s), 2 wait(s)',
                   '| 1 | 6 | settled |', '| 2 | final | settled |', args=args,
                   absent=('inconclusive', 'passed'))
        expect(good.replace(b'\n', b'\r'), 0, ': complete', args=given)

        # The session's own ways to fall short.
        expect(emit('timeout'), 1, 'ended early: timeout', 'wait 1 did not settle: timeout',
               args=given, absent=(': complete',))
        expect(emit('interrupted'), 1, 'ended early: interrupted', absent=(': complete',))
        expect(emit('killed'), 1, 'no clean-quit record', 'no replay-end record')
        expect(emit('refused'), 1, 'refused the trace (invalid at line 2); nothing was replayed')

        # Cut anywhere, a good log is never complete.
        for size in range(1, len(good)):
            status, out, _ = run(good[:size], *given)
            assert status != 0 and ': complete' not in out, (size, out)
        # Any one line missing, even with the later ones renumbered to hide it.
        lines = [json.loads(text) for text in good.splitlines()]
        for gone in range(len(lines)):
            rest = lines[:gone] + lines[gone + 1:]
            plain = ''.join(json.dumps(r) + '\n' for r in rest).encode()
            expect(plain, 1, ': inconclusive', args=given)
            hidden = ''.join(json.dumps({**r, 'seq': i}) + '\n' for i, r in enumerate(rest))
            expect(hidden.encode(), 1, ': inconclusive', args=given)

        # The wrong trace, and none at all. Without --trace a run with no trace is an ordinary one.
        trace.write_bytes(emit('trace').replace(b'wheel 1100 2', b'wheel 1100 3'))
        expect(good, 1, 'not the file given with --trace', args=given)
        trace.write_bytes(emit('trace').replace(b'\n', b'\r\n'))
        expect(good, 0, ': complete', args=given)
        none = (line(0, 'launch', revision=REVISION) + line(1, 'replay', t_ms=1, status='no-trace')
                + line(2, 'quit', t_ms=2, settles=0, dropped=0)).encode()
        expect(none, 0, ': complete', absent=('Trace replay',))
        expect(none, 1, 'found no trace file beside it', args=given)
        expect(session(), 1, 'the log has no replay record', args=given)
        expect(good, 2, 'No such file', args=('--trace', str(Path(temp) / 'missing')))

        # Counts and order that contradict each other.
        expect(good.replace(b'"outcome":"completed","messages":5', b'"outcome":"completed","messages":4'),
               1, 'the trace has 5 message(s) and 2 wait(s), but 4 and 2 were done')
        expect(good.replace(b',"messages":5,"waits":2}', b'}', 1), 1, 'does not say how many steps')
        swapped = lines[:]
        end = next(i for i, r in enumerate(lines) if r['kind'] == 'replay_end')
        swapped[end], swapped[end - 1] = swapped[end - 1], swapped[end]
        expect(''.join(json.dumps({**r, 'seq': i}) + '\n' for i, r in enumerate(swapped)).encode(),
               1, 'out of order')

        # Records that contradict the trace, themselves or the clock. The log's waits are at line 6
        # (5000 ms) and the final one.
        waits = [i for i, r in enumerate(lines) if r['kind'] == 'wait']
        ends = [i for i, r in enumerate(lines) if r['kind'] in ('replay', 'replay_end')]

        def damaged(where, **fields):
            return ''.join(json.dumps({**r, **(fields if i in where else {})}) + '\n'
                           for i, r in enumerate(lines)).encode()
        trace.write_bytes(emit('trace'))
        expect(damaged(()), 0, ': complete', args=given)
        expect(damaged(ends, messages=0), 1, 'the file has 5 message(s) and 2 wait(s), but the '
               'program counted 0 and 2', args=given)
        expect(damaged(waits[:1], line=5), 1, "do not follow the file's wait lines", args=given)
        expect(damaged(waits[:1], timeout_ms=6000), 1, "do not follow the file's", args=given)
        expect(damaged(waits[1:], line=8), 1, "do not follow the file's", args=given)
        for args in ((), given):
            expect(damaged(waits, wait=1), 1, 'wait record 2 is numbered 1', args=args)
            expect(damaged(waits[:1], waited_ms=5001), 1, 'says settled after 5001 of 5000 ms',
                   args=args)
            expect(damaged(waits[:1], waited_ms=5000), 0, ': complete', args=args)
            expect(damaged(waits[:1], waited_ms=None), 1, 'does not say how long', args=args)
        late = [json.loads(text) for text in emit('timeout').splitlines()]
        next(r for r in late if r['kind'] == 'wait')['waited_ms'] = 5000
        expect(''.join(json.dumps(r) + '\n' for r in late).encode(), 1,
               'says timeout after 5000 of 5000 ms')


def main():
    complete = session()
    if len(sys.argv) > 1:
        emitted = subprocess.run([sys.argv[1], '--emit'], check=True,
                                 capture_output=True).stdout
        # The C++ formatter and this file's copy write the same log, byte for byte.
        assert emitted == complete, (emitted, complete)
    if len(sys.argv) > 2:
        replay_logs(sys.argv[2])

    # Complete: launch to clean quit, unbroken.
    text = expect(complete, 0, 'Run `1797163200-00a1b2c3`: complete', 'Mac OS 9.2.2',
                  'screen 1024×768, 16-bit', 'Memory partition 12,288 KB',
                  'Clean quit 30.0 s after launch; 2 settle(s) logged; 0 record(s) dropped',
                  '| 2 | 13.0 | 2101 | 300 | 41 | 17 | 88 | 14 | 9 | 840×700 | 0 |',
                  absent=('inconclusive', 'not measured', 'passed'))
    assert text.count('\n| ') == 3  # header and two settles

    # Truncated: the copy ends inside the quit line, or inside a settle line.
    cut_quit = complete[:complete.rindex(b'"settles"')]
    expect(cut_quit, 1, ': inconclusive', 'line 4 was cut off', 'no clean-quit record')
    cut_settle = complete[:complete.index(b'"bands"', complete.index(b'"seq":2'))]
    expect(cut_settle, 1, 'line 3 was cut off', 'no clean-quit record')
    # Whole JSON but no final end-of-line: the program writes whole lines, so the copy was cut.
    expect(complete.rstrip(b'\n'), 1, 'line 4 has no end-of-line')

    # Missing clean quit: the program crashed or was killed after its last settle.
    expect(session(quit=False), 1, ': inconclusive', 'no clean-quit record: the program crashed',
           'Clean quit: not measured', absent=(': complete',))

    # Launched, then nothing else: no settles, no quit.
    expect(session(settles=0, quit=False), 1, 'Settles: not measured', 'no clean-quit record')

    # Line endings changed by a text-mode transfer still read the same.
    expect(complete.replace(b'\n', b'\r'), 0, ': complete')
    expect(complete.replace(b'\n', b'\r\n'), 0, ': complete')

    # A Fetch MacBinary copy is unwrapped; a damaged header is refused, never guessed at.
    expect(macbinary(complete), 0, ': complete', 'data fork of a MacBinary file')
    damaged = bytearray(macbinary(complete))
    damaged[3] ^= 1
    expect(bytes(damaged), 2, 'header CRC does not match')

    # A missing record, records the program dropped, and the wrong build are inconclusive.
    lines = complete.splitlines(keepends=True)
    expect(b''.join(lines[:1] + lines[2:]), 1, 'is record 2, expected 1 (records are missing)')
    expect(complete.replace(b'"dropped":0', b'"dropped":3'), 1, 'dropped 3 record(s)')
    expect(complete, 1, 'ran build 0123456789ab, not abcdef0', args=('--revision', 'abcdef0'))
    expect(complete, 0, ': complete', args=('--revision', REVISION[:7].upper()))
    expect(complete, 2, 'at least 7 hex digits', args=('--revision', '0123'))
    expect(complete.replace(b'"v":1', b'"v":2', 1), 1, 'log version 2')
    expect(complete.replace(b'"settle"', b'"drug"', 1), 1, "unknown kind 'drug'")
    expect(complete.replace(b'"settle"', b'"drag"', 1), 1, 'counted 0 drag(s) but the log has 1')
    expect(lines[1] + lines[0], 1, 'no launch record at the start')
    expect(complete + lines[2], 1, 'records after the clean-quit record')
    second_quit = json.loads(lines[-1])
    second_quit['seq'] += 1
    expect(complete + json.dumps(second_quit).encode() + b'\n', 1, 'more than one clean-quit record')
    expect(complete.replace(b'"timing_build":true', b'"timing_build":false'), 1,
           'not a timing build')
    expect(complete.replace(b'"timing_build":true,', b''), 0, 'timing build: not measured')
    # Two builds of one revision differ only in this setting, so the report shows it.
    expect(complete.replace(b'"timing_build":true,', b'"timing_build":true,"name_turns":"1,1,0",'), 0,
           'Names by turns: 1,1,0')

    # Values the program cannot write: it has only whole numbers from zero, and one clock.
    expect(complete.replace(b'"names":14', b'"names":-14', 1), 1, 'line 2 has an impossible names: -14')
    expect(complete.replace(b'"names":14', b'"names":1.5', 1), 1, 'line 2 has an impossible names: 1.5')
    expect(complete.replace(b'"t_ms":4000', b'"t_ms":13001'), 1, 'line 3 is timed before')
    expect(complete.replace(b'"t_ms":4000', b'"t_ms":13000'), 0, ': complete')

    # A value the program did not write is "not measured", never a number.
    sparse = complete.replace(b',"max_step_ms":17', b'').replace(b',"system_version":2338', b'')
    expect(sparse, 0, '| 41 | not measured | 88 |', 'Mac OS not measured')

    # Several launches in one file: a crashed run, its cut-off last line (ended by the next launch),
    # then a complete run. --last reports only the newest.
    crashed = session(run='1797160000-00000001', quit=False)
    crashed += b'{"v":1,"run":"1797160000-00000001","seq":3,"kind":"set\n'
    both = crashed + complete
    text = expect(both, 1, 'Run `1797160000-00000001`: inconclusive', 'line 4 is not a log record',
                  'Run `1797163200-00a1b2c3`: complete', '2 run(s)')
    assert text.index('00000001') < text.index('00a1b2c3')
    expect(both, 0, '1 run(s)', 'Run `1797163200-00a1b2c3`: complete', args=('--last',),
           absent=('00000001',))

    # Nothing that reads as a timing log at all.
    expect(b'', 2, 'no timing-log records')
    expect(b'hello\n', 2, 'no timing-log records')
    print('classic timing report: all checks passed')


if __name__ == '__main__':
    main()
