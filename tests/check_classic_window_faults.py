#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""Does the Classic window check notice a broken program (#256)? Run by hand; it takes minutes.

    check_classic_window_faults.py SYSTEMLESS SIT_PACK

Builds the timing edition of this commit as it is, then with one fault at a time put into the
Classic front end, replays tests/classic-replay/windows.txt in the emulator, and holds each log to
the sound build's. The sound build must pass and every fault must be caught by the check named for
it. Needs podman and bubblewrap. Works on a copy; the checkout is not touched."""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FRONT_END = 'src/platform/os9/main.cpp'
REPAINT = 'presentation_.repaint(presentation_held(model_),'
COPY = 'copy(0, fb_->height(), repaint == ClassicRepaint::Convert);'
NOTE = '        redraw_ |= fx.redraw;\n'
NAMED = 'bar_progress(model_, runner_.job()), '
# (what is wrong, [(text, its replacement)], the check that must notice)
FAULTS = [
    ('an uncover during a hold shows the unfinished globe',
     [(REPAINT, 'presentation_.repaint(false,')], 'covered during a held drag'),
    ('an uncover during a hold is ignored',
     [(COPY, f'if (!presentation_held(model_)) {COPY}')], 'covered during a held drag'),
    ('an uncover repaints the top half', [(COPY, COPY.replace('height(),', 'height() / 2,'))],
     'covered while still'),
    ('a Find choice is outlined on the old view (#421)',
     [(NOTE, ''), ('            reshow();\n#ifdef GLOBE_TIMING_TITLE\n        if (pointer_up',
                   f'            reshow();\n{NOTE}#ifdef GLOBE_TIMING_TITLE\n        if (pointer_up')],
     'Find showed nothing early'),
    ('the selected country is not outlined',
     [(f'{NAMED}model_.selection);\n{after}', f'{NAMED}Selection{{}});\n{after}')
      for after in ('        shown_quick_', '            shown_quick_')], 'same as build'),
]


def main():
    emulator, pack = (Path(arg).resolve() for arg in sys.argv[1:3])
    with tempfile.TemporaryDirectory(dir=os.environ.get('SCRATCH')) as temp:
        copy = Path(temp) / 'src'
        subprocess.run(['git', 'clone', '-q', '--shared', ROOT, copy], check=True)
        trace = copy / 'tests/classic-replay/windows.txt'
        sound = (copy / FRONT_END).read_text()

        def replay(name):
            log = Path(temp) / f'{name}.jsonl'
            env = {**os.environ, 'GLOBE_TIMING_TITLE': 'ON'}
            for command in ([copy / 'tools/build-os9.sh', '--floppy'],
                            [copy / 'tools/replay-in-emulator.sh', emulator, pack,
                             copy / 'build-os9-floppy/PoodleEarth-Finder.bin', trace, log]):
                done = subprocess.run(command, cwd=copy, env=env, capture_output=True, text=True)
                if done.returncode:
                    sys.exit(f'{name}: {command[0]} failed\n{done.stdout[-2000:]}{done.stderr[-2000:]}')
            return log

        def judge(log, baseline):
            done = subprocess.run(
                [sys.executable, copy / 'tools/classic_window_check.py', log, '--trace', trace,
                 '--baseline', baseline, '--size-box-line'], capture_output=True, text=True)
            return done.returncode, done.stdout

        baseline = replay('sound')
        status, text = judge(replay('again'), baseline)
        print(text)
        if status:
            sys.exit('the sound build does not pass, so nothing can be said about faults')
        missed = 0
        for number, (what, edits, check) in enumerate(FAULTS, 1):
            source = sound
            for old, new in edits:
                if source.count(old) != 1:
                    sys.exit(f'fault "{what}" no longer fits {FRONT_END}: {old!r}')
                source = source.replace(old, new)
            (copy / FRONT_END).write_text(source)
            status, text = judge(replay(f'fault{number}'), baseline)
            caught = status == 1 and any(
                line.startswith('DIFFERS') and check in line for line in text.splitlines())
            missed += not caught
            print(f'{"caught" if caught else "MISSED"}: {what}')
            if not caught:
                print(text)
        return 1 if missed else 0


if __name__ == '__main__':
    sys.exit(main())
