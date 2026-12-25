#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""Judge the frame-time budget for country names during a drag (#346) from one Classic log.

    classic_names_cost.py LOG --revision HASH --trace tests/classic-replay/names_cost.txt

Uses the most recent run in LOG. The trace turns the same globe nine times in one launch: a warm-up,
then four pairs with country names off/on, on/off, off/on, on/off. The measured quantity is the
incremental cost of enabling country names: a pair's mean frame time with names on minus its mean
with names off. That is everything the setting changes in a frame, not only the drawing of text.

The rules were recorded on #346 before any native run. They are engineering decision rules, not a
claim of statistical significance.

    pass          all four differences are at or below 5 ms per frame
    fail          all four differences are above 5 ms per frame
    inconclusive  mixed differences, incomplete evidence, or an unstable baseline: the names-off
                  means spread (largest minus smallest) by more than 10% of their median

A names-off spread of half the budget or more is flagged even when it is within 10%. The verdict says
nothing about how smooth the motion looks; that is a person's judgment.

Exit status: 0 pass, 1 fail, 3 inconclusive, 2 if a file cannot be read or the trace is not a
nine-turn comparison.
"""
import argparse
import sys
from fractions import Fraction
from pathlib import Path
from statistics import median

import classic_timing_report as timing

BUDGET_US = 5000
MAX_SPREAD = Fraction(10, 100)
CADENCE = 4
ORDER = ('off', 'on', 'on', 'off', 'off', 'on', 'on', 'off')  # after the warm-up
COUNTS = ('cadence', 'frames', 'frame_us', 'frame_max_us', 'name_frames', 'selections', 'place_us',
          'draw_us')


def planned_turns(trace):
    """[(names setting, moves)] for each drag of the trace; None if it is not the comparison."""
    turns, motions, setting, moves = [], [], None, None
    for line in trace.replace(b'\r\n', b'\n').replace(b'\r', b'\n').decode('ascii').splitlines():
        words = line.split()
        if words[:2] == ['names', 'country']:
            setting = words[2]
        elif words[:1] == ['down']:
            moves = [(int(words[1]), *words[2:])]
        elif words[:1] == ['move']:
            moves.append((int(words[1]), *words[2:]))
        elif words[:1] == ['up']:
            start = moves[0][0]
            motions.append([(time - start, *at) for time, *at in moves])
            turns.append((setting, len(moves) - 1))
    if tuple(setting for setting, _ in turns[1:]) != ORDER or turns[0][0] != 'on':
        return None
    return turns if all(motion == motions[0] for motion in motions) else None


def evidence_problems(drags, turns):
    """Why the drag records are not nine matched turns of the planned comparison."""
    if len(drags) != len(turns):
        return [f'the trace has {len(turns)} turns but the log has {len(drags)} drag record(s)']
    problems = []
    for number, (drag, (setting, moves)) in enumerate(zip(drags, turns), 1):
        missing = [key for key in COUNTS if type(drag.get(key)) is not int]
        if missing or type(drag.get('country_names')) is not bool:
            problems.append(f'turn {number} lacks {", ".join(missing or ["country_names"])}')
            continue
        names = 'on' if drag['country_names'] else 'off'
        if names != setting:
            problems.append(f'turn {number} ran with country names {names}, not {setting}')
        if drag['cadence'] != CADENCE:
            problems.append(f'turn {number} ran at cadence {drag["cadence"]}, not {CADENCE}')
        if drag['frames'] != moves:
            problems.append(f'turn {number} drew {drag["frames"]} frames, not {moves}')
        expected = moves if setting == 'on' else 0
        if drag['name_frames'] != expected:
            problems.append(f'turn {number} drew names in {drag["name_frames"]} frames, '
                            f'not {expected}')
        if not drag['frame_us'] >= drag['frame_max_us'] > 0:
            problems.append(f'turn {number} has impossible frame times')
        if setting == 'off' and drag['selections']:
            problems.append(f'turn {number} selected names with names off')
    if not problems:
        selections = {drag['selections'] for drag in drags if drag['country_names']}
        if len(selections) != 1 or 0 in selections:
            problems.append(f'the names-on turns selected names {sorted(selections)} times, '
                            'not equally often')
    return problems


def judge(means):
    """(verdict, reasons, notes, differences, spread) from the eight mean frame times in us."""
    pairs = [means[i:i + 2] for i in range(0, 8, 2)]
    settings = [ORDER[i:i + 2] for i in range(0, 8, 2)]
    differences = [pair[s.index('on')] - pair[s.index('off')] for pair, s in zip(pairs, settings)]
    off = [mean for mean, setting in zip(means, ORDER) if setting == 'off']
    spread = max(off) - min(off)
    notes = []
    if 2 * spread >= BUDGET_US:
        notes.append(f'the names-off means spread by {spread / 1000:.2f} ms, comparable to the '
                     f'{BUDGET_US / 1000:g} ms budget')
    if spread > MAX_SPREAD * median(off):
        return ('inconclusive', ['unstable baseline: the names-off means spread by more than '
                                 f'{float(MAX_SPREAD):.0%} of their median'],
                notes, differences, spread)
    over = sum(difference > BUDGET_US for difference in differences)
    if over == 0:
        return 'pass', [], notes, differences, spread
    if over == len(differences):
        return 'fail', [], notes, differences, spread
    return ('inconclusive', [f'{over} of {len(differences)} differences are above the budget'],
            notes, differences, spread)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    parser.add_argument('log', type=Path)
    parser.add_argument('--revision', required=True)
    parser.add_argument('--trace', required=True, type=Path)
    args = parser.parse_args(argv)
    revision = args.revision.lower()
    if len(revision) < 7 or any(c not in '0123456789abcdef' for c in revision):
        parser.error('--revision needs at least 7 hex digits')
    try:
        trace = args.trace.read_bytes()
        data, _ = timing.unwrap(args.log.read_bytes())
    except (OSError, ValueError) as error:
        print(f'classic_names_cost: {error}', file=sys.stderr)
        return 2
    try:
        turns = planned_turns(trace)
    except (ValueError, IndexError, AttributeError, TypeError):
        turns = None
    if not turns:
        print(f'{args.trace}: not a nine-turn country-names comparison', file=sys.stderr)
        return 2
    runs, _ = timing.parse(data)
    if not runs:
        print(f'{args.log}: no timing-log records', file=sys.stderr)
        return 2
    run = timing.check(runs[-1], revision, timing.trace_identity(trace))
    drags = run['drags']
    reasons = list(run['problems']) + evidence_problems(drags, turns)
    print('## Incremental frame cost of country names during a drag\n')
    print(f'Run `{run["run"]}`. Budget {BUDGET_US / 1000:g} ms per frame, on minus off.\n')
    if reasons:
        print('**Budget verdict: inconclusive** (incomplete evidence): ' + '; '.join(reasons) + '.')
        return 3
    means = [Fraction(drag['frame_us'], drag['frames']) for drag in drags]
    ms = lambda us: f'{float(us) / 1000:.2f}'  # noqa: E731
    print('| turn | pair | names | frames | mean frame ms | longest frame ms | placing ms per frame |'
          ' drawing ms per frame |')
    print('|' + '---|' * 8)
    for index, (drag, mean) in enumerate(zip(drags, means)):
        cells = (index + 1, (index + 1) // 2 or 'warm-up', turns[index][0], drag['frames'],
                 ms(mean), ms(drag['frame_max_us']), ms(Fraction(drag['place_us'], drag['frames'])),
                 ms(Fraction(drag['draw_us'], drag['frames'])))
        print('| ' + ' | '.join(map(str, cells)) + ' |')
    verdict, reasons, notes, differences, spread = judge(means[1:])
    off = [mean for mean, setting in zip(means[1:], ORDER) if setting == 'off']
    print('\nOn minus off, pairs 1 to 4: ' + ', '.join(ms(d) for d in differences) + ' ms per frame.')
    print(f'Names-off mean frames: median {ms(median(off))} ms, spread {ms(spread)} ms '
          f'({float(spread / median(off)):.1%}).')
    for note in notes:
        print(f'Flag: {note}.')
    print(f'\n**Budget verdict: {verdict}**' + (f' ({"; ".join(reasons)})' if reasons else '') + '.')
    print('Engineering decision rule, not statistical significance. Smoothness is judged by eye.')
    return {'pass': 0, 'fail': 1, 'inconclusive': 3}[verdict]


if __name__ == '__main__':
    sys.exit(main())
