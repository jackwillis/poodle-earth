#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""The Mac OS 9 acceptance kit: made from a stand-in build and packer in a scratch repository, and
judging logs from the host model of the replay.

    test_classic_kit.py TEST_TRACE_REPLAY
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MODEL_REVISION = b'0123456'  # the revision in the model's logs
RUNS = {'1': 'smoke.txt', '2': 'held_drag.txt', '3': 'names_cost.txt'}
PACKER = '#!/bin/sh\nwhile [ "$1" != -o ]; do shift; done\nout=$2; shift 2\necho "$@" >"$out"\n'


def run(*command, status=0, cwd=None):
    env = {**os.environ, 'GIT_CONFIG_GLOBAL': os.devnull, 'GIT_CONFIG_NOSYSTEM': '1'}
    done = subprocess.run([str(part) for part in command], cwd=cwd, env=env, text=True,
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    assert done.returncode == status, (command, done.returncode, done.stdout)
    return done.stdout


def contents(folder):
    return {str(path.relative_to(folder)): path.read_bytes()
            for path in folder.rglob('*') if path.is_file()}


def main():
    traces = ROOT / 'tests/classic-replay'
    logs = {number: subprocess.run([sys.argv[1], '--emit', 'names-cost', traces / name],
                                   check=True, capture_output=True).stdout
            for number, name in RUNS.items()}
    with tempfile.TemporaryDirectory() as temp:
        temp = Path(temp)
        source, packer = temp / 'source', temp / 'packer'
        for folder in ('tools/classic-kit', 'tests/classic-replay'):
            shutil.copytree(ROOT / folder, source / folder)
        for name in ('classic_names_cost.py', 'classic_timing_report.py'):
            shutil.copy(ROOT / 'tools' / name, source / 'tools')
        packer.write_text(PACKER)
        packer.chmod(0o755)
        git = ('git', '-c', 'user.name=Test', '-c', 'user.email=test@example.com')
        run('git', 'init', '-q', cwd=source)
        run('git', 'add', 'tools', 'tests', cwd=source)
        run(*git, 'commit', '-q', '-m', 'kit', cwd=source)
        full = run('git', 'rev-parse', 'HEAD', cwd=source).strip()

        build = source / 'build-os9-floppy'
        build.mkdir()
        app, info = build / 'PoodleEarth-Finder.bin', build / 'build-info.txt'
        good_app, good_info = 'app PoodleEarth-trace', f'revision={full}\ntree=clean\n'

        def make(name, status=0, phrase='', app_text=good_app, info_text=good_info):
            app.write_text(app_text)
            info.write_text(info_text)
            script = source / 'tools/classic-kit/make-kit.sh'
            output = run(script, packer, temp / name, status=status)
            assert phrase in output, output
            assert (temp / name).exists() == (name != 'no')
            return temp / name

        kit = make('kit')
        again = make('again')
        # The stand-in packer writes its arguments, which hold the kit's own path.
        plain = [{name: data.replace(str(folder).encode(), b'') for name, data in
                  contents(folder).items() if name != 'SHA256SUMS'} for folder in (kit, again)]
        assert plain[0] == plain[1] and len(plain[0]) == 19, sorted(plain[0])
        run('sha256sum', '-c', '--quiet', 'SHA256SUMS', cwd=kit)
        assert not any(re.search(rb'@[A-Z]+@', data) for data in contents(kit).values())
        packed = [(kit / 'send-to-mac' / f'PE-{full[:7]}-{name}.sit').read_text()
                  for name in ('1-smoke', '2-held', '3-names', '4-cover')]
        assert ['PoodleEarth-trace.txt=' in text for text in packed] == [True, True, True, False]
        for number, text in enumerate(packed, 1):
            assert f'read-me-{number}.txt' in text

        make('kit', 1, 'exists')
        make('no', 1, 'not a timing build', app_text='app')
        make('no', 1, 'is not of', info_text=f'revision={"0" * 40}\ntree=clean\n')
        make('no', 1, 'of a changed tree', info_text=f'revision={full}\ntree=dirty\n')
        with (source / 'tools/classic-kit/answers.txt').open('a') as answers:
            answers.write('changed\n')
        make('no', 1, 'the checkout is changed')

        def check(status, *phrases, **changed):
            for path in (kit / 'returned').glob('*.jsonl'):
                path.unlink()
            for number, log in {**logs, **{key[-1]: log for key, log in changed.items()}}.items():
                if log is not None:
                    log = log.replace(MODEL_REVISION, full[:7].encode())
                    (kit / 'returned' / f'{number}.jsonl').write_bytes(log)
            output = run(kit / 'check-returned.sh', status=status)
            for phrase in phrases:
                assert phrase in output, (phrase, output)

        complete = [f'run {number} replay: complete' for number in RUNS]
        check(0, *complete, 'names budget: pass')
        # A slow result is a verdict; a missing, cut or swapped log is not evidence.
        def slower(match):  # 10 ms more in each of a turn's 60 frames
            return b'"frame_us":%d,"frame_max_us":%d' % (int(match[1]) + 600000,
                                                         int(match[2]) + 10000)
        slow = b''.join(re.sub(rb'"frame_us":(\d+),"frame_max_us":(\d+)', slower, line)
                        if b'"country_names":true' in line else line
                        for line in logs['3'].splitlines(keepends=True))
        check(0, *complete, 'names budget: FAIL', run3=slow)
        check(1, 'run 1 replay: no log', *complete[1:], run1=None)
        check(1, 'run 2 replay: INCONCLUSIVE', run2=logs['2'][:len(logs['2']) // 2])
        check(1, 'run 2 replay: INCONCLUSIVE', run2=logs['1'])
        check(1, 'run 3 replay: INCONCLUSIVE', run3=logs['3'][:len(logs['3']) // 2])
    print('ok')


if __name__ == '__main__':
    main()
