#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""Does the Classic window check notice a broken program (#256)? Run by hand; it takes minutes.

    check_classic_window_faults.py SYSTEMLESS SIT_PACK [--logs DIR]

Builds the timing edition of this commit, then again with one fault at a time put into the Classic
front end, replays tests/classic-replay/windows.txt in the emulator, and holds each to the first
build with tools/classic_window_rehearsal.py. An unchanged build must be accepted, and every fault
must be caught by the check named for it: a build or replay that fails, or a run without a verdict,
is not a catch. It works on a clone of the last commit, so uncommitted changes are refused. Each
fault is a commit there, so every build says what it was built from. Needs podman, bubblewrap, a
Systemless binary and tools/sit-pack, built."""
import argparse
import contextlib
import io
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import classic_window_rehearsal as rehearsal  # noqa: E402

FRONT_END = 'src/platform/os9/main.cpp'
REPAINT = 'retained_repaint(presentation_held(model_),'
COPY = 'copy(0, fb_->height(), repaint == RetainedRepaint::Convert);'
NOTE = '        redraw_ |= fx.redraw;\n'
RESHOW = '''            reshow(); // after a job started and the redraw is noted: see Effects::recompose
'''
NAMED = 'bar_progress(model_, runner_.job()), '
# (what is wrong, [(text, its replacement)], the check that must notice)
FAULTS = [
    ('an uncover during a hold shows the unfinished globe',
     [(REPAINT, 'retained_repaint(false,')], 'covered during a held drag'),
    ('an uncover during a hold is ignored',
     [(COPY, f'if (!presentation_held(model_)) {COPY}')], 'covered during a held drag'),
    ('an uncover repaints the top half', [(COPY, COPY.replace('height(),', 'height() / 2,'))],
     'covered while still'),
    ('a Find choice is outlined on the old view (#421)',
     [(NOTE, ''), (RESHOW, RESHOW + NOTE)], 'Find showed nothing early'),
    ('the selected country is not outlined',
     [(f'{NAMED}model_.selection, model_.view);\n{after}',
       f'{NAMED}Selection{{}}, model_.view);\n{after}')
      for after in ('        shown_quick_', '            shown_quick_')],
     'same picture as the baseline'),
]


def run(*command, cwd):
    env = {**os.environ, 'GLOBE_TIMING_TITLE': 'ON'}
    for role in ('AUTHOR', 'COMMITTER'):
        env |= {f'GIT_{role}_NAME': 'fault check', f'GIT_{role}_EMAIL': 'none'}
    done = subprocess.run(command, cwd=cwd, env=env, capture_output=True, text=True)
    if done.returncode:
        sys.exit(f'{command[0]} failed\n{done.stdout[-2000:]}{done.stderr[-2000:]}')
    return done.stdout.strip()


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    parser.add_argument('systemless', type=lambda path: Path(path).resolve())
    parser.add_argument('sit_pack', type=lambda path: Path(path).resolve())
    parser.add_argument('--logs', type=lambda path: Path(path).resolve(), help='keep the logs here')
    args = parser.parse_args()
    if run('git', 'status', '--porcelain', '--untracked-files=no', cwd=ROOT):
        sys.exit('commit first: the check works on the last commit')
    with tempfile.TemporaryDirectory(dir=os.environ.get('SCRATCH')) as temp:
        copy, logs = Path(temp) / 'src', args.logs or Path(temp) / 'logs'
        run('git', 'clone', '-q', '--shared', ROOT, copy, cwd=ROOT)
        source_file = copy / FRONT_END
        sound = source_file.read_text()

        def build(name, message):
            """Commits the clone as it stands, builds it, and returns (folder, revision)."""
            if message:
                run('git', 'commit', '-qam', message, '--allow-empty', cwd=copy)
            run(copy / 'tools/build-os9.sh', '--floppy', cwd=copy)
            folder = Path(temp) / name
            folder.mkdir()
            for file in ('build-info.txt', rehearsal.APPLICATION):
                shutil.copy(copy / 'build-os9-floppy' / file, folder)
            return folder, run('git', 'rev-parse', 'HEAD', cwd=copy)

        baseline = build('baseline', None)

        def judge(name, message):
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                status = rehearsal.rehearse(args.systemless, args.sit_pack, *build(name, message),
                                            *baseline, logs / name)
            return status, out.getvalue()

        status, text = judge('unchanged', 'unchanged, for another revision')
        print(text, flush=True)
        if status:
            sys.exit('the sound build does not pass, so nothing can be said about faults')
        missed = 0
        for number, (what, edits, check) in enumerate(FAULTS, 1):
            source = sound
            for old, new in edits:
                if source.count(old) != 1:
                    sys.exit(f'fault "{what}" no longer fits {FRONT_END}: {old!r}')
                source = source.replace(old, new)
            source_file.write_text(source)
            status, text = judge(f'fault{number}', f'fault: {what}')
            caught = status == 1 and any(
                line.startswith('DIFFERS') and check in line for line in text.splitlines())
            missed += not caught
            print(f'{"caught" if caught else "MISSED"}: {what}\n    by: {check}', flush=True)
            if not caught:
                print(text)
        print(f'{len(FAULTS) - missed} of {len(FAULTS)} faults caught')
        return 1 if missed else 0


if __name__ == '__main__':
    sys.exit(main())
