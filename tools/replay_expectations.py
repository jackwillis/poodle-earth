# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""What a reader should see at each wait of a replayed trace, written by hand (#381).

A line that starts with '#=' after a wait states one fact about that wait. A replay ignores it, as
any comment, so one file serves every front end. The facts come from a map, the user guide and
Jack's decisions, never from the program's output. They hold in a window of any size, so a click has
to land where it means the same in all of them. A front end that agrees with replay_outcome shares
its update(), so agreement cannot show that update() is right. These can.

    #= centered on 30.044 31.236     latitude and longitude, within 0.01 degree
    #= north up
    #= selected Cairo                or: nothing selected
    #= look relief                   also: graticule on|off, borders on|off
    #= same selection as wait 3
    #= centered west of wait 3       also east, north, south: by at least one degree
    #= larger than wait 3            also smaller than, same size as
    #= same view as wait 3           centre, north and size
    #= same as wait 3                the view, selection, look and layers
"""
import json
import math
import re
import subprocess

STATE_TOLERANCE = 1e-5  # states have six decimals, and processors round differently


def parts(state):
    """The text of src/platform/common/model_state.hpp as {key: [words]}."""
    found, key = {}, None
    for word in state.split():
        if word in ('facing', 'up', 'radius', 'selected', 'look', 'graticule', 'borders'):
            key = word
            found[key] = []
        elif key is not None:
            found[key].append(word)
    return found


class Seen:
    def __init__(self, wait):
        self.state, self.name = parts(wait['state']), wait['name']
        x, y, z = map(float, self.state['facing'])
        self.latitude = math.degrees(math.asin(max(-1.0, min(1.0, y))))
        self.longitude = math.degrees(math.atan2(x, z))
        self.up = [float(v) for v in self.state['up']]
        self.radius = float(self.state['radius'][0])
        # North up: the view's up direction is the pole's, seen from here.
        across = math.hypot(x, z)
        north = (-x * y / across, across, -z * y / across) if across > 1e-6 else (0, 1, 0)
        self.north_up = math.dist(north, self.up) < 1e-4

    def east_of(self, other):
        return (self.longitude - other.longitude + 180) % 360 - 180

    def same_view(self, other):
        apart = math.dist([float(v) for v in self.state['facing'] + self.state['up']],
                          [float(v) for v in other.state['facing'] + other.state['up']])
        return apart < 1e-4 and self.same_size(other)

    def same_size(self, other):
        return abs(self.radius - other.radius) <= 1e-4 * other.radius


def holds(fact, seen, wait):
    """Whether the fact is true of this wait. wait(n) gives an earlier one."""
    if m := re.fullmatch(r'centered on (-?[\d.]+) (-?[\d.]+)', fact):
        turn = (seen.longitude - float(m[2]) + 180) % 360 - 180
        return abs(seen.latitude - float(m[1])) < 0.01 and abs(turn) < 0.01
    if fact == 'north up':
        return seen.north_up
    if fact == 'nothing selected':
        return seen.state['selected'] == ['none']
    if m := re.fullmatch(r'selected (.+)', fact):
        return seen.name == m[1]
    if m := re.fullmatch(r'(look|graticule|borders) (\w+)', fact):
        return seen.state[m[1]] == [m[2]]
    if m := re.fullmatch(r'centered (west|east|north|south) of wait (\d+)', fact):
        other = wait(int(m[2]))
        east, north = seen.east_of(other), seen.latitude - other.latitude
        return {'west': -east, 'east': east, 'north': north, 'south': -north}[m[1]] >= 1
    if m := re.fullmatch(r'(larger than|smaller than|same size as) wait (\d+)', fact):
        other = wait(int(m[2]))
        if m[1] == 'same size as':
            return seen.same_size(other)
        return not seen.same_size(other) and (seen.radius > other.radius) == (m[1][0] == 'l')
    if m := re.fullmatch(r'same view as wait (\d+)', fact):
        return seen.same_view(wait(int(m[1])))
    if m := re.fullmatch(r'same selection as wait (\d+)', fact):
        return seen.state['selected'] == wait(int(m[1])).state['selected']
    if m := re.fullmatch(r'same as wait (\d+)', fact):
        other = wait(int(m[1]))
        return seen.same_view(other) and all(seen.state[k] == other.state[k] for k in
                                             ('selected', 'look', 'graticule', 'borders'))
    raise ValueError(f'not a fact this tool knows: {fact}')


def facts(trace):
    """[(wait number, line number, fact)] of a trace's text. The end of a trace is a wait too."""
    out, waits = [], 0
    for number, line in enumerate(trace.splitlines(), 1):
        if line.startswith('#='):
            if waits == 0:
                raise ValueError(f'line {number}: a fact comes after the wait it is about')
            out.append((waits, number, line[2:].strip()))
        elif line.split()[:1] == ['wait']:
            waits += 1
    return out


def broken_facts(trace, waits):
    """The facts of a trace's text that are not true of its waits, as readable lines. waits holds
    the state and name at each one, in order, as tests/replay_outcome.cpp prints them."""
    out = []
    for number, line, fact in facts(trace):
        def wait(n, limit=number):
            if not 0 < n < limit:
                raise ValueError(f'line {line}: wait {n} is not an earlier wait')
            return Seen(waits[n - 1])
        if number > len(waits):
            out.append(f'wait {number}: not reached (line {line}: {fact})')
        elif not holds(fact, Seen(waits[number - 1]), wait):
            out.append(f'wait {number}: not "{fact}" (line {line}): {waits[number - 1]["state"]}')
    return out


def expected_outcome(program, trace, width, height):
    """The state (src/platform/common/model_state.hpp) and selected name at each wait of the trace
    file, from the host program."""
    done = subprocess.run([str(program), str(trace), str(width), str(height)],
                          capture_output=True, text=True, check=True)
    return [json.loads(line) for line in done.stdout.splitlines()]


def state_differences(expected, actual):
    """What differs between two states, as 'expected X, got Y' for each part; [] if nothing."""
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
