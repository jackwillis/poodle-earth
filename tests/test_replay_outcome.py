# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""One trace, one outcome (#381): the host's expected outcome against what each trace says a reader
should see, a modelled Classic log, and the real X11 program.

    test_replay_outcome.py REPLAY_OUTCOME host TEST_TRACE_REPLAY
    test_replay_outcome.py REPLAY_OUTCOME x11 POODLE_EARTH_X11     (under a private X server)
"""
import json
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
from replay_expectations import (broken_facts, expected_outcome, facts,  # noqa: E402
                                 state_differences)

REPORT = ROOT / 'tools/classic_timing_report.py'
SCENARIOS = [ROOT / f'tests/classic-replay/{name}.txt'
             for name in ('journey', 'finding', 'turning')]
WINDOWS = ROOT / 'tests/classic-replay/windows.txt'  # resizes the window, so not for X11
JOURNEY = SCENARIOS[0]


def host(outcome, model):
    # What each trace says a reader should see, at sizes from a small window to a large one.
    for trace in (*SCENARIOS, WINDOWS):
        text = trace.read_text()
        assert facts(text), trace
        for size in ((420, 440), (560, 520), (804, 646), (1100, 900)):
            waits = expected_outcome(outcome, trace, *size)
            assert all(wait['settled'] for wait in waits), (trace, size)
            assert not broken_facts(text, waits), (trace, size, broken_facts(text, waits))
    # The checker itself must notice: each fact is false of a wait it was not written for.
    text = SCENARIOS[1].read_text()
    waits = expected_outcome(outcome, SCENARIOS[1], 420, 440)
    for wrong, phrase in (([waits[0]] * len(waits), 'wait 2: not "selected Quito"'),
                          (waits[:-2], 'not reached')):
        assert any(phrase in problem for problem in broken_facts(text, wrong)), phrase
    for bad in ('#= north up\nwait settled 9\n', 'wait settled 9\n#= about here\n',
                'wait settled 9\n#= same as wait 1\n'):
        try:
            broken_facts(bad, waits)
        except ValueError:
            continue
        raise AssertionError(bad)

    small = expected_outcome(outcome, JOURNEY, 420, 440)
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
    judge(1, 'wait 5 (Cairo): selected: expected place 6, got none',
          state=('selected place 6', 'selected none'))
    judge(1, 'wait 5 (Cairo): facing: expected', state=('facing 0', 'facing -0'))
    judge(1, 'wait 5: state not measured', state=None)


def x11(outcome, program):
    def run(job):
        """One part of a trace, up to one wait: X11 has no wait line, so each is a run of its own."""
        size, want, part = job
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / 'part.txt'
            path.write_text(part)
            done = subprocess.run(
                [program, '--size', '%dx%d' % size, '--script', path, '--strict-script',
                 '--idle-seconds', '1', '--stats'], check=True, capture_output=True, text=True)
        return size, want, state_differences(want['state'], json.loads(done.stdout)['state'])

    jobs = []
    for trace, size in ((JOURNEY, (420, 440)), *((t, (560, 520)) for t in SCENARIOS)):
        lines = trace.read_text().splitlines(keepends=True)
        ends = [i for i, line in enumerate(lines) if line.startswith('wait')] + [len(lines)]
        expected = expected_outcome(outcome, trace, *size)
        assert len(expected) == len(ends)
        jobs += [(size, want, ''.join(x for x in lines[:end] if not x.startswith('wait')))
                 for want, end in list(zip(expected, ends))[1:-1]]
    with ThreadPoolExecutor(4) as pool:
        for size, want, found in pool.map(run, jobs):
            assert not found, (size, want, found)


if __name__ == '__main__':
    {'host': host, 'x11': x11}[sys.argv[2]](sys.argv[1], sys.argv[3])
    print('ok')
