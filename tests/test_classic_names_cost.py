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
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import classic_names_cost as cost  # noqa: E402

TRACE = ROOT / 'tests/classic-replay/names_cost.txt'
REVISION = '0123456'
VERDICTS = {0: 'pass', 1: 'fail', 3: 'inconclusive'}


def main():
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
                            for turn, us in enumerate((warm_up, *means), 1)})

        run(good, 0, 'pairs 1 to 4: 3.50, 3.50, 3.50, 3.50 ms', '| 1 | warm-up | on | 60 | 43.50 |',
            '| 9 | 4 | off | 60 | 40.00 |', 'median 40.00 ms, spread 0.00 ms (0.0%)',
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
                ({2: {'selections': 1}}, 'turn 2 selected names with names off'),
                ({3: {'selections': 14}}, 'not equally often'),
                ({4: {'cadence': 1}}, 'turn 4 ran at cadence 1, not 4'),
                ({6: {'frame_us': 0}}, 'turn 6 has impossible frame times'),
                ({6: {'frame_us': None}}, 'turn 6 lacks frame_us'),
                ({6: {'country_names': 1}}, 'turn 6 lacks country_names')):
            run(changed(turns), 3, 'incomplete evidence', phrase)
        run(changed(selections=0), 3, 'not equally often')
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
        run(good, 3, 'not the file given with --trace', trace=other)
        other.write_bytes(text.replace(b'names country off', b'names country on', 1))
        run(good, 2, 'not a nine-turn', trace=other)
        head, last = text.rsplit(b' 440 304', 1)
        other.write_bytes(head + b' 441 304' + last)
        run(good, 2, 'not a nine-turn', trace=other)
        run(good, 2, 'not a nine-turn', trace=ROOT / 'tests/data/classic_held_uncover.txt')
        run(good, 2, 'No such file', trace=Path(temp) / 'missing')
        other.write_bytes(text.replace(b'\n', b'\r'))
        run(good, 0, trace=other)
    print('classic names cost: all checks passed')


if __name__ == '__main__':
    main()
