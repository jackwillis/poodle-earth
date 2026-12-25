#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""The #346 budget tool on logs the Classic log code wrote, and on damaged ones.

    test_classic_names_cost.py TEST_TRACE_REPLAY
"""
import contextlib
import io
import json
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import classic_names_cost as cost  # noqa: E402

TRACE = ROOT / 'tests/classic-replay/names_cost.txt'
REVISION = '0123456'
VERDICTS = {0: 'pass', 1: 'fail', 3: 'inconclusive'}


def check_protocol(text):
    """The approved file, read here without the tool: nine turns, each reset, settled, given its
    names setting and settled again before the same 60 moves at the same pace."""
    steps = [line.split() for line in text.decode('ascii').splitlines() if line[:1] != '#']
    assert len(steps) == 9 * 67
    turns = [steps[i:i + 67] for i in range(0, len(steps), 67)]
    wait = ['wait', 'settled', '120000']
    for turn, setting in zip(turns, 'on off on on off off on on off'.split()):
        assert turn[0][0::2] == ['key', 'reset'] and turn[1] == turn[3] == turn[66] == wait
        assert turn[2] == ['names', 'country', setting]
        assert [step[0] for step in turn[4:66]] == ['down'] + ['move'] * 60 + ['up']
    paths = [[(int(step[1]) - int(turn[0][1]), step[2:]) for step in turn[4:66]] for turn in turns]
    assert all(path == paths[0] for path in paths)
    assert len({tuple(at) for _, at in paths[0][:61]}) == 61  # every move really moves


def main():
    check_protocol(TRACE.read_bytes())
    good = subprocess.run([sys.argv[1], '--emit', 'names-cost', str(TRACE)], check=True,
                          capture_output=True).stdout
    lines = [json.loads(text) for text in good.splitlines()]
    at = [i for i, record in enumerate(lines) if record['kind'] == 'drag']
    assert len(at) == 9

    with tempfile.TemporaryDirectory() as temp:
        def run(raw, status, *phrases, trace=TRACE, revision=REVISION, absent=()):
            path = Path(temp) / 'log'
            path.write_bytes(raw)
            out = io.StringIO()
            with contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
                try:
                    got = cost.main([str(path), '--revision', revision, '--trace', str(trace)])
                except SystemExit as exit_:
                    got = exit_.code
            text = out.getvalue()
            assert got == status, (status, got, text)
            for word in VERDICTS.values():
                assert (f'Budget verdict: {word}' in text) == (word == VERDICTS.get(status)), text
            for phrase in phrases:
                assert phrase in text, (phrase, text)
            for phrase in absent:
                assert phrase not in text, (phrase, text)

        def changed(turns=None, **every):
            """The good log with fields of the drags replaced: {turn: {field: value}}."""
            copy = [dict(record) for record in lines]
            for turn in range(1, 10):
                copy[at[turn - 1]].update({**every, **(turns or {}).get(turn, {})})
            return ''.join(json.dumps(record) + '\n' for record in copy).encode()

        def timed(warm_up, *means):
            """The good log with these mean frame times in us, turns 2 to 9 after the warm-up."""
            return changed({turn: {'frame_us': 60 * us, 'frame_max_us': us}
                            for turn, us in enumerate((warm_up, *means), 1)}, place_us=0, draw_us=0)

        def replaced(kind, number=None, raw=False, **fields):
            """The good log with fields of its records of `kind` replaced, in all or only one."""
            copy = [dict(record) for record in lines]
            of = [record for record in copy if record['kind'] == kind]
            for record in of if number is None else [of[number - 1]]:
                record.update(fields)
            return copy if raw else written(copy)

        def written(records):
            return ''.join(json.dumps({**r, 'seq': i}) + '\n'
                           for i, r in enumerate(records)).encode()

        run(good, 0, 'pairs 1 to 4: 3.50, 3.50, 3.50, 3.50 ms', '| 1 | warm-up | on | 60 | 43.50 | 43.50 | 0.50 | 3.00 |',
            '| 9 | 4 | off | 60 | 40.00 | 40.00 | 0.00 | 0.00 |', 'median 40.00 ms, spread 0.00 ms (0.0%)',
            absent=('Flag:',))
        # Order off/on, on/off, off/on, on/off. Exactly at the budget passes; 1 us over does not.
        run(timed(0 + 1, 40000, 45000, 45000, 40000, 40000, 45000, 45000, 40000), 0)
        run(timed(1, 40000, 45001, 45001, 40000, 40000, 45001, 45001, 40000), 1)
        for one in ((40000, 45001, 45000, 40000, 40000, 45000, 45000, 40000),
                    (40000, 45001, 45001, 40000, 40000, 45001, 45000, 40000)):
            run(timed(1, *one), 3, 'of 4 differences are above the budget')
        # Pair by pair and by sign: names on faster than off is a negative cost, and passes.
        run(timed(1, 40000, 41000, 42000, 40000, 40000, 43000, 39000, 40000), 0,
            'pairs 1 to 4: 1.00, 2.00, 3.00, -1.00 ms')
        # The baseline: a spread of exactly 10% of the median is stable, more is not, even if every
        # difference would pass or every one fail. Half the budget or more is flagged either way.
        run(timed(1, 38000, 39000, 41000, 40000, 40000, 41000, 43000, 42000), 0,
            'Flag: the names-off means spread by 4.00 ms')
        run(timed(1, 38000, 39000, 41000, 40000, 40000, 41000, 43000, 42001), 3, 'unstable baseline')
        run(timed(1, 38000, 59000, 61000, 40000, 40000, 61000, 63000, 42001), 3, 'unstable baseline')
        run(timed(1, 40000, 41000, 41000, 40000, 40000, 41000, 43000, 42499), 0, absent=('Flag:',))
        run(timed(1, 40000, 41000, 41000, 40000, 40000, 41000, 43000, 42500), 0, 'Flag:')
        # The warm-up is never judged.
        run(timed(900000, 40000, 41000, 41000, 40000, 40000, 41000, 41000, 40000), 0)

        # Evidence that does not match the plan is never a pass or a fail.
        for turns, phrase in (
                ({2: {'country_names': True}}, 'turn 2 ran with country names on, not off'),
                ({3: {'country_names': False}}, 'turn 3 ran with country names off, not on'),
                ({5: {'frames': 59}}, 'turn 5 drew 59 frames, not 60'),
                ({1: {'frames': 61}}, 'turn 1 drew 61 frames, not 60'),
                ({2: {'name_frames': 1}}, 'turn 2 drew names in 1 frames, not 0'),
                ({3: {'name_frames': 59}}, 'turn 3 drew names in 59 frames, not 60'),
                ({2: {'selections': 1}}, 'turn 2 selected names 1 times, not 0'),
                ({3: {'selections': 14}}, 'turn 3 selected names 14 times, not 15'),
                ({4: {'cadence': 1}}, 'turn 4 ran at cadence 1, not 4'),
                ({6: {'frame_us': 0}}, 'turn 6 has impossible frame times'),
                ({6: {'frame_us': 0, 'frame_max_us': 0}}, 'turn 6 has impossible frame times'),
                ({6: {'frame_us': None}}, 'turn 6 lacks frame_us'),
                ({6: {'country_names': 1}}, 'turn 6 lacks country_names'),
                # Frame times that contradict each other: 60 frames of at most 39999 us are less
                # than 2400000 us, and no single frame is longer than all of them.
                ({5: {'frame_max_us': 39999}}, 'turn 5 has impossible frame times'),
                ({5: {'frame_max_us': 2400001}}, 'turn 5 has impossible frame times'),
                ({3: {'place_us': -1}}, 'turn 3 has impossible placing or drawing times'),
                ({3: {'draw_us': -1}}, 'turn 3 has impossible placing or drawing times'),
                ({3: {'place_us': 1305000, 'draw_us': 1305001}}, 'turn 3 has impossible placing'),
                ({2: {'place_us': 1}}, 'turn 2 has impossible placing'),
                ({2: {'draw_us': 1}}, 'turn 2 has impossible placing')):
            run(changed(turns), 3, 'incomplete evidence', phrase)
        # The limits themselves are possible: uneven frames, and a frame that is all names.
        run(changed({5: {'frame_max_us': 40000}}), 0)
        run(changed({5: {'frame_max_us': 2400000}}), 0)
        run(changed({3: {'place_us': 1305000, 'draw_us': 1305000}}), 0)
        for selections in (0, -1, 60):  # 60: the names were chosen in every frame, not every fourth
            run(changed({t: {'selections': selections} for t in (1, 3, 4, 7, 8)}), 3,
                f'turn 1 selected names {selections} times, not 15')
        run(changed(place_us=10**12, draw_us=10**12), 3, 'impossible placing or drawing')

        # Replay records that contradict each other or the trace. The report checks these for every
        # replay; here they must also withhold the verdict.
        both = replaced('replay', raw=True, messages=0)
        both[-2]['messages'] = 0
        run(written(both), 3, 'the file has 576 message(s) and 28 wait(s), but the program counted 0')
        run(replaced('wait', wait=1), 3, 'wait record 2 is numbered 1')
        run(replaced('wait', waited_ms=120001), 3, 'says settled after 120001 of 120000 ms')
        run(replaced('wait', waited_ms=120000), 0)
        run(written(lines + lines[-1:]), 3, 'more than one clean-quit record')
        run(replaced('launch', timing_build=False), 3, 'not a timing build')
        # A turn logged on the wrong side of a wait.
        moved = lines[:]
        moved.insert(at[1] - 1, moved.pop(at[1]))
        assert moved[at[1]]['kind'] == 'wait'
        moved[at[1] - 1] = {**moved[at[1] - 1], 't_ms': moved[at[1] - 2]['t_ms']}
        run(written(moved), 3, 'not in the order of the trace')
        run(good, 3, 'not abcdef0', revision='abcdef0')
        run(good, 2, 'at least 7 hex digits', revision='abc')
        # Any one line missing, even with the later ones renumbered to hide it; a cut-off log.
        for gone in range(len(lines)):
            rest = lines[:gone] + lines[gone + 1:]
            raw = ''.join(json.dumps({**r, 'seq': i}) + '\n' for i, r in enumerate(rest)).encode()
            run(raw, 3)
        for size in range(len(good) // 50, len(good), len(good) // 50):
            run(good[:size], 3)
        run(b'', 2, 'no timing-log records')

        # Only the comparison trace will do, and it must be the one that was replayed.
        other = Path(temp) / 'trace'
        text = TRACE.read_bytes()
        other.write_bytes(text.replace(b'wait settled 120000', b'wait settled 110000', 1))
        run(good, 2, 'not the approved nine-turn', trace=other)
        run(replaced('replay', crc32=1), 3, 'not the file given with --trace')
        other.write_bytes(text.replace(b'names country off', b'names country on', 1))
        run(good, 2, 'not the approved nine-turn', trace=other)
        head, last = text.rsplit(b' 440 304', 1)
        other.write_bytes(head + b' 441 304' + last)
        run(good, 2, 'not the approved nine-turn', trace=other)
        run(good, 2, 'not the approved nine-turn', trace=ROOT / 'tests/data/classic_held_uncover.txt')
        run(good, 2, 'No such file', trace=Path(temp) / 'missing')
        # Nor another file that was really replayed, so that the log names it: a zoom in place of one
        # reset, no resets, or one other path in all nine turns.
        for old, new, times in ((b'key 6952 reset', b'wheel 6952 2', 1), (b' reset', b' plus', -1),
                                (b' 440 304', b' 441 304', -1)):
            changed_trace = text.replace(old, new, times)
            assert changed_trace != text
            other.write_bytes(changed_trace)
            run(replaced('replay', bytes=len(changed_trace), crc32=zlib.crc32(changed_trace)), 2,
                'not the approved nine-turn', trace=other)
        for end in (b'\r', b'\r\n'):
            other.write_bytes(text.replace(b'\n', end))
            run(good, 0, trace=other)
    print('classic names cost: all checks passed')


if __name__ == '__main__':
    main()
