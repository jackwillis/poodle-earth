# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""The window check's verdicts (#256), on logs written here for the approved trace: what it accepts,
catches, and refuses to judge. What the program itself logs is test_window_check.cpp's subject."""
import contextlib
import copy
import io
import json
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import classic_timing_report as timing  # noqa: E402
import classic_window_check as window  # noqa: E402
import classic_window_rehearsal as rehearsal  # noqa: E402

TRACE_FILE = ROOT / 'tests/classic-replay/windows.txt'
TRACE = TRACE_FILE.read_bytes()
# The approved trace's readings, written out by hand from the file: (line, moments, held, size).
OPENING = (792, 716)
SCENARIOS = [
    (5, ('settled',), False, OPENING),
    (9, ('covering', 'damaged', 'uncovered'), False, OPENING),  # covered while still
    (10, ('settled',), False, OPENING),
    (18, ('covering', 'damaged', 'uncovered'), True, OPENING),  # twice during a held drag
    (20, ('covering', 'damaged', 'uncovered'), True, OPENING),
    (23, ('settled',), False, OPENING),
    (27, ('finding', 'found'), False, OPENING),  # Quito
    (28, ('settled',), False, OPENING),
    (31, ('finding', 'found'), False, OPENING),  # Algeria
    (32, ('settled',), False, OPENING),
    (38, ('settled',), False, (500, 400)),  # smaller
    (42, ('covering', 'damaged', 'uncovered'), False, (500, 400)),
    (43, ('settled',), False, (500, 400)),
    (46, ('settled',), False, (640, 560)),  # larger
    (0, ('settled',), False, (640, 560)),
]
CANDIDATE, BASELINE = 'a' * 40, 'b' * 40
LAUNCH = {'timing_build': True, 'system_version': 0x922, 'screen_width': 1280,
          'screen_height': 960, 'screen_depth': 32, 'pane_width': 792, 'pane_height': 716}


def pictures():
    out = []
    for line, moments, held, (width, rows) in SCENARIOS:
        for moment in moments:
            record = {'moment': moment, 'line': line, 'read': True, 'held': held,
                      'owed': moment == 'found', 'width': width, 'rows': rows, 'sum': 1000 + line,
                      'read_us': 90000}
            if moment in window.COMPARED:
                changed = rows if moment == 'damaged' else 0
                record.update(changed=changed, first=0, last=max(changed - 1, 0))
            if moment == 'damaged':
                record['sum'] = 9
            out.append(record)
    return out


def log(windows, revision=CANDIDATE, check=True, **launch):
    """A whole log, each reading beside the wait of its line as the program writes it."""
    messages, waits = timing.trace_steps(TRACE)
    size, crc = timing.trace_identity(TRACE)
    replay = {'status': 'ready', 'line': 0, 'bytes': size, 'crc32': crc, 'messages': messages,
              'waits': len(waits)}
    if check:
        replay['window_check'] = True
    records, left = [('launch', LAUNCH | {'revision': revision} | launch), ('replay', replay)], [
        *windows]
    for n, (line, limit) in enumerate(waits, 1):
        while left and left[0]['line'] and (left[0]['line'] < line or not line):
            records.append(('window', left.pop(0)))
        records.append(('wait', {'wait': n, 'line': line, 'outcome': 'settled', 'waited_ms': 5,
                                 'timeout_ms': limit}))
        while left and left[0]['line'] == line:
            records.append(('window', left.pop(0)))
    records += [('window', w) for w in left]
    records += [('replay_end', {'outcome': 'completed', 'messages': messages,
                                'waits': len(waits)}),
                ('quit', {'settles': 0, 'drags': 0, 'dropped': 0})]
    return ''.join(json.dumps({'v': 1, 'run': 'r', 'seq': seq, 'kind': kind, 't_ms': seq * 100,
                               **rest}) + '\n' for seq, (kind, rest) in enumerate(records)).encode()


def judge(raw, baseline=None, revision=CANDIDATE, baseline_revision=BASELINE, trace=TRACE,
          emulator=False):
    baseline = log(pictures(), BASELINE) if baseline is None else baseline
    with tempfile.TemporaryDirectory() as temp:
        paths = [Path(temp) / name for name in ('log', 'base', 'trace')]
        for path, data in zip(paths, (raw, baseline, trace)):
            path.write_bytes(data)
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            if emulator:
                status = window.verdict(paths[0], revision, paths[1], baseline_revision, paths[2],
                                        emulator=True)
            else:
                status = window.main([str(paths[0]), '--revision', revision, '--baseline',
                                      str(paths[1]), '--baseline-revision', baseline_revision,
                                      '--trace', str(paths[2])])
        return status, out.getvalue()


def expect(status, phrase, *args, **more):
    got, text = judge(*args, **more)
    assert got == status and phrase in text, (status, phrase, got, text)


def without(*lines):
    return [w for w in pictures() if w['line'] not in lines]


def changed(at_line, at_moment, /, **change):
    windows = pictures()
    next(w for w in windows if (w['line'], w['moment']) == (at_line, at_moment)).update(change)
    return windows


def refuses(argv):
    with contextlib.redirect_stderr(io.StringIO()):
        try:
            window.main(argv)
        except SystemExit as stop:
            return stop.code == 2
    return False


def main():
    expect(0, 'ok: covered during a held drag, came back (2)', log(pictures()))
    expect(0, 'ok: same picture as the baseline (25)', log(pictures()))

    # What it must catch.
    half = {'changed': 358, 'first': 358, 'last': 715}
    expect(1, 'DIFFERS: covered while still, came back', log(changed(9, 'uncovered', **half)))
    expect(1, 'DIFFERS: covered during a held drag, came', log(changed(20, 'uncovered', **half)))
    expect(1, 'DIFFERS: Find showed nothing early',
           log(changed(31, 'found', changed=300, first=9, last=700)))
    expect(1, 'line 46, settled', log(changed(46, 'settled', sum=4)))
    # A window it cannot see must not pass for one that is right.
    expect(1, 'DIFFERS: the reading sees the window', log(changed(18, 'damaged', changed=0, sum=1)))

    # Leaving out any one scenario is no verdict, also when both builds left it out alike. The
    # earlier judge passed the second and third: one held uncover and one Find stood for two.
    for line, moments, *_ in SCENARIOS:
        windows = without(line)
        assert len(windows) == len(pictures()) - len(moments)
        expect(2, 'should be', log(windows))
        expect(2, 'should be', log(windows), log(windows, BASELINE))
        expect(2, 'should be', log(pictures()), log(windows, BASELINE))
    both = without(20, 31)
    expect(2, 'should be line 20, covering, 792x716, drag held', log(both), log(both, BASELINE))
    # So is half a scenario, one too many, one in the place of another, and one at the wrong size.
    for at in range(len(pictures())):
        windows = pictures()
        del windows[at]
        expect(2, 'should be', log(windows), log(windows, BASELINE))
        windows = pictures()
        windows.insert(at, copy.copy(windows[at]))
        expect(2, 'should be', log(windows), log(windows, BASELINE))
    for change in ({'held': False}, {'line': 18}, {'width': 791}, {'rows': 715}, {'moment': 'odd'}):
        windows = changed(20, 'covering', **change)
        expect(2, 'should be line 20, covering', log(windows), log(windows, BASELINE))
    windows = [w | {'width': 792, 'rows': 716} for w in pictures()]  # it never resized
    expect(2, 'should be line 38, settled, 500x400', log(windows), log(windows, BASELINE))
    expect(2, 'no render was owed', log(changed(31, 'found', owed=False)))

    # Damaged evidence.
    expect(2, 'could not be read', log(changed(9, 'covering', read=False)))
    expect(2, 'has no usable sum', log(changed(9, 'covering', sum='1')))
    expect(2, 'has no usable line',
           log(pictures()).replace(b'"line": 9, "read"', b'"line": "9", "read"'))
    expect(2, 'no comparison with the reading before',
           log([{k: v for k, v in w.items() if k != 'changed'} if w['moment'] == 'found' else w
                for w in pictures()]))
    expect(2, 'the run is inconclusive',
           log(pictures()).replace(b'"outcome": "completed"', b'"outcome": "timeout"'))
    expect(2, 'did not check its window', log(pictures(), check=False))

    # The evidence must be of these two builds, this trace and one machine.
    expect(2, 'the run is inconclusive: ran build aaaaaaaaaaaa', log(pictures()), revision='c' * 40)
    expect(2, 'the run is inconclusive: ran build bbbbbbbbbbbb', log(pictures()),
           baseline_revision='c' * 40)
    expect(2, 'not a whole revision', log(pictures()), revision='aaaaaaa')
    expect(2, 'compares a build with itself', log(pictures()), log(pictures()),
           baseline_revision=CANDIDATE)
    expect(2, 'not the approved trace', log(pictures()),
           trace=TRACE.replace(b'tick 8120\nexpose\n', b'tick 8120\n'))
    for key, other in (('screen_depth', 16), ('pane_width', 640), ('system_version', 0x904)):
        windows = pictures() if key != 'pane_width' else [
            w | {'width': 640} if w['width'] == 792 else w for w in pictures()]
        expect(2, f'cannot be compared: {key}', log(pictures()), log(windows, BASELINE,
                                                                     **{key: other}))
    whole = ['x', '--revision', CANDIDATE, '--baseline', 'y', '--baseline-revision', BASELINE,
             '--trace', str(TRACE_FILE)]
    for option in range(1, len(whole), 2):
        assert refuses(whole[:option] + whole[option + 2:]), whole[option]

    # The size box's line fails a log, whatever is asked of the command. Only a caller that ran the
    # emulator accepts it: in that row, after an uncover, and the same in both builds.
    line = {'changed': 1, 'first': 701, 'last': 701}
    boxed = changed(9, 'uncovered', **line)
    expect(1, 'line 9: the row of the size box line', log(boxed), log(boxed, BASELINE))
    assert refuses([*whole, '--size-box-line']) and refuses([*whole, '--emulator'])
    expect(0, 'accepted in the emulator only, line 9', log(boxed), log(boxed, BASELINE),
           emulator=True)
    expect(0, 'not evidence about Mac OS', log(boxed), log(boxed, BASELINE), emulator=True)
    expect(1, 'line 9, uncovered', log(changed(9, 'uncovered', **line, sum=5)), emulator=True)
    for other in ({'changed': 1, 'first': 700, 'last': 700},
                  {'changed': 2, 'first': 701, 'last': 702}):
        expect(1, 'rows differ', log(changed(9, 'uncovered', **other)), emulator=True)
    expect(1, 'DIFFERS: Find showed nothing early', log(changed(27, 'found', **line)),
           emulator=True)

    # The emulator command takes builds, not logs, and only clean ones of the revision named.
    with tempfile.TemporaryDirectory() as temp:
        info = Path(temp) / 'build-info.txt'
        assert rehearsal.built_from(Path(temp), CANDIDATE)
        info.write_text(f'revision={CANDIDATE}\ntree=dirty\n')
        assert 'uncommitted' in rehearsal.built_from(Path(temp), CANDIDATE)
        info.write_text(f'revision={CANDIDATE}\ntree=clean\n')
        assert rehearsal.built_from(Path(temp), CANDIDATE) is None
        assert 'not ' + BASELINE in rehearsal.built_from(Path(temp), BASELINE)


if __name__ == '__main__':
    main()
    print('ok')
