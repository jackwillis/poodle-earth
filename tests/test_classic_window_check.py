# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""The window check's verdicts (#256), on logs written here: what it accepts, what it catches, and
what it refuses to judge. What the program itself logs is test_window_check.cpp's subject."""
import contextlib
import io
import json
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import classic_timing_report as timing  # noqa: E402
import classic_window_check as window  # noqa: E402

TRACE = b'check window\nwait settled 9000\nexpose\ndown 1 9 9\nmove 2 50 9\nexpose\nup 3\n' \
        b'found 4 place 4 30 31\n'
LAUNCH = {'timing_build': True, 'revision': 'a' * 40, 'system_version': 0x922, 'screen_width': 1280,
          'screen_height': 960, 'screen_depth': 32, 'pane_width': 792, 'pane_height': 716}


def pictures():
    def one(moment, total, held=False, changed=None):
        record = {'moment': moment, 'read': True, 'held': held, 'rows': 716, 'sum': total,
                  'read_us': 90000}
        if changed is not None:
            record.update(changed=changed, first=0, last=max(changed - 1, 0))
        return record
    return [one('settled', 1), one('covering', 1), one('damaged', 9, changed=716),
            one('uncovered', 1, changed=0), one('covering', 2, True),
            one('damaged', 9, True, 716), one('uncovered', 2, True, 0), one('finding', 2),
            one('found', 2, changed=0), one('settled', 3)]


def log(windows, launch=None, check=True):
    messages, waits = timing.trace_steps(TRACE)
    size, crc = timing.trace_identity(TRACE)
    replay = {'status': 'ready', 'line': 0, 'bytes': size, 'crc32': crc, 'messages': messages,
              'waits': len(waits)}
    if check:
        replay['window_check'] = True
    wait = [{'wait': n, 'line': line, 'outcome': 'settled', 'waited_ms': 5, 'timeout_ms': limit}
            for n, (line, limit) in enumerate(waits, 1)]
    records = [('launch', LAUNCH | (launch or {})), ('replay', replay), ('wait', wait[0]),
               *(('window', w) for w in windows[:-1]), ('wait', wait[1]),
               *(('window', w) for w in windows[-1:]),
               ('replay_end', {'outcome': 'completed', 'messages': messages, 'waits': len(waits)}),
               ('quit', {'settles': 0, 'drags': 0, 'dropped': 0})]
    return ''.join(json.dumps({'v': 1, 'run': 'r', 'seq': seq, 'kind': kind, 't_ms': seq * 100,
                               **rest}) + '\n' for seq, (kind, rest) in enumerate(records)).encode()


def judge(raw, *args, baseline=None):
    with tempfile.TemporaryDirectory() as temp:
        paths = [Path(temp) / name for name in ('log', 'trace', 'base')]
        for path, data in zip(paths, (raw, TRACE, baseline or b'')):
            path.write_bytes(data)
        if baseline is not None:
            args = (*args, '--baseline', str(paths[2]))
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            status = window.main([str(paths[0]), '--trace', str(paths[1]), *args])
        return status, out.getvalue()


def expect(status, phrase, raw, *args, **more):
    got, text = judge(raw, *args, **more)
    assert got == status and phrase in text, (status, phrase, got, text)


def changed(at, **change):
    windows = pictures()
    windows[at].update(change)
    return log(windows)


def main():
    good = log(pictures())
    expect(0, 'ok: covered during a held drag, came back (1)', good, '--revision', 'aaaaaaa')
    expect(0, 'ok: same as build bbbbbbb (10)', good,
           baseline=log(pictures(), {'revision': 'b' * 40}))

    # What it must catch.
    half = {'changed': 358, 'first': 358, 'last': 715}
    expect(1, 'DIFFERS: covered while still, came back', changed(3, **half))
    expect(1, 'DIFFERS: covered during a held drag, came back', changed(6, **half))
    expect(1, 'DIFFERS: Find showed nothing early', changed(8, changed=300, first=9, last=700))
    expect(1, 'picture 10 (settled, at 1.', changed(9, sum=4), baseline=good)
    # A window it cannot see must not pass for one that is right.
    expect(1, 'DIFFERS: the reading sees the window', changed(2, changed=0, sum=1))

    # The size box's line: named, and accepted only on request, in that row, after an uncover.
    line = {'changed': 1, 'first': 701, 'last': 701}
    expect(1, '(the size box line)', changed(3, **line))
    expect(0, 'accepted, at', changed(3, **line), '--size-box-line')
    expect(1, 'rows differ, 700 to 700', changed(3, changed=1, first=700, last=700),
           '--size-box-line')
    expect(1, 'rows differ, 701 to 702', changed(3, changed=2, first=701, last=702),
           '--size-box-line')
    expect(1, 'DIFFERS: Find showed nothing early', changed(8, **line), '--size-box-line')

    # What it must not judge.
    expect(2, 'could not be read', changed(0, read=False))
    expect(2, 'the run is inconclusive', good.replace(b'"outcome": "completed"', b'"outcome": "timeout"'))
    expect(2, 'the run is inconclusive', good, '--revision', 'ccccccc')
    expect(2, 'did not ask for the window check', log(pictures(), check=False))
    expect(2, 'has no uncovered record', log(pictures()[:3] + pictures()[4:]))
    expect(2, 'has no pair', log([pictures()[0]] + pictures()[2:]))
    expect(2, 'has no usable sum', changed(0, sum='1'))
    expect(2, 'settled pictures', log(pictures()[1:]))
    expect(2, 'NOT MEASURED: Find showed nothing early', log(pictures()[:7] + pictures()[9:]))
    for key, other in (('screen_depth', 16), ('pane_width', 640), ('system_version', 0x904)):
        expect(2, f'cannot be compared: {key}', good, baseline=log(pictures(), {key: other}))
    expect(2, 'at other moments', good, baseline=log(pictures()[:7] + pictures()[9:]))


if __name__ == '__main__':
    main()
    print('ok')
