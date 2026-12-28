# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""One trace, one outcome (#381): the host's expected outcome against known places, a modelled
Classic log, and the real X11 program.

    test_replay_outcome.py REPLAY_OUTCOME host TEST_TRACE_REPLAY
    test_replay_outcome.py REPLAY_OUTCOME x11 POODLE_EARTH_X11     (under a private X server)
"""
import json
import math
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
from classic_timing_report import expected_outcome, state_differences  # noqa: E402

REPORT = ROOT / 'tools/classic_timing_report.py'
JOURNEY = ROOT / 'tests/classic-replay/journey.txt'


def numbers(state, key, count):
    words = state.split()
    at = words.index(key) + 1
    return [float(word) for word in words[at:at + count]]


def host(outcome, model):
    # Stated from the map and the trace, not from the program: what a reader would say happened.
    small = expected_outcome(outcome, JOURNEY, 420, 440)
    large = expected_outcome(outcome, JOURNEY, 804, 646)
    assert all(wait['settled'] for wait in small + large)
    assert [w['name'] for w in small] == ['', 'Algeria', 'Algeria', 'Algeria'] + ['Cairo'] * 5
    assert [w['name'] for w in large] == ['', '', 'Algeria', 'Algeria'] + ['Cairo'] * 5
    for waits in (small, large):
        states = [w['state'] for w in waits]
        turned = numbers(states[3], 'facing', 3)
        assert turned[0] < numbers(states[2], 'facing', 3)[0] - 0.1, 'dragged east, faces west'
        x, y, z = numbers(states[4], 'facing', 3)
        assert abs(math.degrees(math.asin(y)) - 30.044) < 0.001
        assert abs(math.degrees(math.atan2(x, z)) - 31.236) < 0.001
        assert numbers(states[5], 'radius', 1)[0] > numbers(states[4], 'radius', 1)[0]
        assert 'look relief graticule off' in states[5]
        assert states[7] == states[8]  # the click off the globe

    assert not state_differences(small[0]['state'], small[0]['state'].replace('0.342020', '0.342021'))
    assert state_differences(small[1]['state'], small[2]['state'].replace('map', 'relief')) == [
        'look: expected map, got relief']

    # A log from the host model of the Classic loop, at its own size.
    log = subprocess.run([model, '--emit', 'names-cost', JOURNEY], check=True,
                         capture_output=True, text=True).stdout
    records = [json.loads(line) for line in log.splitlines()]
    records[0].update(pane_width=160, pane_height=120)

    def judge(status, phrase, **changed):
        """The report's verdict when the fifth wait's record is changed."""
        lines = [dict(record) for record in records]
        fifth = [r for r in lines if r['kind'] == 'wait'][4]
        for key, change in changed.items():
            if change is None:
                del fifth[key]
            else:
                fifth[key] = fifth[key].replace(*change)
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / 'log.jsonl'
            path.write_text(''.join(json.dumps(r) + '\n' for r in lines))
            done = subprocess.run([sys.executable, REPORT, path, '--trace', JOURNEY, '--outcome',
                                   outcome], capture_output=True, text=True)
        assert done.returncode == status and phrase in done.stdout, (done.stdout, done.stderr)
        assert ': complete' in done.stdout  # the evidence is whole, wherever the globe ended up

    judge(0, 'as expected at every wait')
    judge(1, 'wait 5 (Cairo): selected: expected place 4, got none',
          state=('selected place 4', 'selected none'))
    judge(1, 'wait 5 (Cairo): facing: expected', state=('facing 0', 'facing -0'))
    judge(1, 'wait 5: state not measured', state=None)


def x11(outcome, program):
    lines = JOURNEY.read_text().splitlines(keepends=True)
    ends = [i for i, line in enumerate(lines) if line.startswith('wait')] + [len(lines)]
    with tempfile.TemporaryDirectory() as temp:
        trace = Path(temp) / 'part.txt'
        for size in ((420, 440), (560, 520)):
            expected = expected_outcome(outcome, JOURNEY, *size)
            assert len(expected) == len(ends)
            # X11 has no wait line, so each part of the journey is a run of its own.
            for want, end in list(zip(expected, ends))[1:-1]:
                trace.write_text(''.join(x for x in lines[:end] if not x.startswith('wait')))
                done = subprocess.run(
                    [program, '--size', '%dx%d' % size, '--script', trace, '--strict-script',
                     '--idle-seconds', '1', '--stats'], check=True, capture_output=True, text=True)
                state = json.loads(done.stdout)['state']
                found = state_differences(want['state'], state)
                assert not found, (size, want, found)


if __name__ == '__main__':
    {'host': host, 'x11': x11}[sys.argv[2]](sys.argv[1], sys.argv[3])
    print('ok')
