# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""A default X11 settle refines once, like Classic; an imported finer pack adds a second job.

The view is zoomed in far enough that a half-degree level, if present, is chosen as the
target. Without --elevation the built-in terrain is the one-degree level alone (#368), so
the settle must run one job. With the half-degree pack imported it must run two, present
correctly and become quiet, as before.
"""
import json
from pathlib import Path
import subprocess
import sys
import tempfile

app, fine_pack = sys.argv[1:]


def settle(directory, extra):
    trace = Path(directory) / 'view.txt'
    trace.write_text('wheel 0 20\ntick 150\ntick 151\n')
    result = subprocess.run([app, '--size', '320x240', '--strict-script', '--script', str(trace),
                             '--idle-seconds', '2', '--verify-pixels', '--stats', *extra],
                            capture_output=True, text=True, check=True)
    stats = json.loads(result.stdout)
    assert stats['verified_frames'] == stats['presentations'], stats
    assert stats['idle_frames'] == 0, stats
    assert stats['idle_cpu_ms'] < 50, stats
    return stats


with tempfile.TemporaryDirectory() as directory:
    default = settle(directory, [])
    assert default['elevation_pack_count'] == 1, default
    assert default['refinement_jobs'] == 1, default

    imported = settle(directory, ['--elevation', fine_pack])
    assert imported['elevation_pack_count'] == 2, imported
    assert imported['refinement_jobs'] == 2, imported
    assert imported['refine_bands'] > default['refine_bands'], (default, imported)
    print(json.dumps({'default': default, 'imported': imported}))
