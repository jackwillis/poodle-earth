#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""Replays windows.txt in two timing builds in the Systemless emulator and judges the pictures.

    classic_window_rehearsal.py SYSTEMLESS SIT_PACK --candidate BUILD --revision HASH
                                --baseline BUILD --baseline-revision HASH [--logs DIR]

BUILD is a folder that `GLOBE_TIMING_TITLE=ON tools/build-os9.sh --floppy` made
(build-os9-floppy). It must have been built from a clean tree of the named revision.

This is the only place where the emulator's own fault is accepted: Systemless 0.146.0 to 0.149.0
draws the size box's line, 15 rows from the bottom, whatever the application does (#415). It takes
applications and runs the emulator itself, so that a log from a Mac cannot come this way. The line
must still be the same in both builds. The judging is classic_window_check.py's, and so are the exit
status and the limits. Functional evidence only: Systemless is not Mac OS, and its times mean
nothing.
"""
import argparse
import hashlib
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import classic_window_check as window  # noqa: E402

TRACE = ROOT / 'tests/classic-replay/windows.txt'
APPLICATION = 'PoodleEarth-Finder.bin'


def built_from(build, revision):
    """Why the build is not of a clean tree of `revision`, or None."""
    try:
        lines = (build / 'build-info.txt').read_text().splitlines()
    except OSError as error:
        return str(error)
    info = dict(line.split('=', 1) for line in lines if '=' in line)
    if info.get('revision') != revision:
        return f'{build} was built from {info.get("revision")}, not {revision}'
    if info.get('tree') != 'clean':
        return f'{build} was built from a tree with uncommitted changes'
    return None


def replay(emulator, pack, build, log):
    done = subprocess.run([ROOT / 'tools/replay-in-emulator.sh', emulator, pack,
                           build / APPLICATION, TRACE, log], capture_output=True, text=True)
    return None if done.returncode == 0 else f'{build}: the replay failed: {done.stderr[-500:]}'


def rehearse(emulator, pack, candidate, revision, baseline, baseline_revision, logs):
    """Prints the report and returns the exit status."""
    logs.mkdir(parents=True, exist_ok=True)
    for name, build, built in (('candidate', candidate, revision),
                               ('baseline', baseline, baseline_revision)):
        problem = built_from(build, built) or replay(emulator, pack, build, logs / f'{name}.jsonl')
        if problem:
            print(f'no verdict: {problem}')
            return 2
        digest = hashlib.sha256((build / APPLICATION).read_bytes()).hexdigest()
        print(f'{name} application SHA-256 {digest}')
    return window.verdict(logs / 'candidate.jsonl', revision, logs / 'baseline.jsonl',
                          baseline_revision, TRACE, emulator=True)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    parser.add_argument('systemless', type=Path)
    parser.add_argument('sit_pack', type=Path)
    parser.add_argument('--candidate', type=Path, required=True)
    parser.add_argument('--revision', type=str.lower, required=True)
    parser.add_argument('--baseline', type=Path, required=True)
    parser.add_argument('--baseline-revision', type=str.lower, required=True)
    parser.add_argument('--logs', type=Path, help='keep the two logs in this folder')
    args = parser.parse_args(argv)
    with tempfile.TemporaryDirectory() as temp:
        return rehearse(args.systemless, args.sit_pack, args.candidate, args.revision,
                        args.baseline, args.baseline_revision, args.logs or Path(temp))


if __name__ == '__main__':
    sys.exit(main())
