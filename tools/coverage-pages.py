#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""Prepare a scoped, revision-labelled coverage landing page and SVG badges."""
import argparse
import html
import json
import math
import re
import shutil
from pathlib import Path


def eligible_run(run, repository):
    """Only completed Checks pushes on this repository's main may supply public evidence."""
    return (run.get('head_branch') == 'main' and run.get('event') == 'push'
            and run.get('status') == 'completed' and run.get('conclusion') == 'success'
            and run.get('head_repository', {}).get('full_name') == repository
            and run.get('path') == '.github/workflows/checks.yml')


def metric(summary, name):
    covered, total = summary[name + '_covered'], summary[name + '_total']
    if type(covered) is not int or type(total) is not int or not 0 <= covered <= total or total == 0:
        raise ValueError('invalid coverage counts: ' + name)
    value = 100 * covered / total
    if not math.isfinite(value):
        raise ValueError('invalid percentage')
    return f'{value:.1f}%'


def badge(label, value):
    # Fixed generous widths keep the SVG self-contained, with no remote fonts or scripts.
    return (f'<svg xmlns="http://www.w3.org/2000/svg" width="300" height="24" '
            f'role="img" aria-label="{html.escape(label + ": " + value, quote=True)}">'
            '<rect width="300" height="24" rx="3" fill="#334155"/>'
            f'<text x="10" y="16" fill="white" font-family="sans-serif" font-size="12">'
            f'{html.escape(label + ": " + value)}</text></svg>\n')


def publish(destination, source=None, revision=None, run_url=None):
    destination.mkdir(parents=True, exist_ok=True)
    line = branch = 'unavailable'
    detail = 'No successful main-branch coverage artifact is available yet.'
    if source is not None:
        if not revision or not re.fullmatch(r'[0-9a-f]{40}', revision):
            raise ValueError('expected full tested revision')
        if not run_url or not re.fullmatch(r'https://github.com/jackwillis/poodle-earth/actions/runs/[0-9]+', run_url):
            raise ValueError('unexpected workflow URL')
        # The artifact must describe the same checkout as the selected main workflow run.
        if (source / 'build.txt').read_text().splitlines()[0] != revision:
            raise ValueError('artifact revision does not match workflow run')
        summary = json.loads((source / 'summary.json').read_text())
        if not summary.get('files') or not (source / 'index.html').is_file():
            raise ValueError('incomplete coverage artifact')
        line, branch = metric(summary, 'line'), metric(summary, 'branch')
        shutil.copytree(source, destination / 'report', dirs_exist_ok=True)
        detail = (f'Tested revision: <code>{revision}</code>. '
                  f'<a href="{run_url}">Workflow run and date</a>. '
                  '<a href="report/build.txt">Build provenance</a>. '
                  '<a href="report/index.html">Annotated source report</a>.')
    (destination / 'badge.svg').write_text(badge('Portable core lines', line))
    (destination / 'branches.svg').write_text(badge('Portable core branches', branch))
    (destination / 'index.html').write_text(
        '<!doctype html><html lang="en"><meta charset="utf-8">'
        '<meta name="viewport" content="width=device-width, initial-scale=1">'
        '<title>Poodle Earth coverage</title><main><h1>Portable core coverage</h1>'
        f'<p>Lines: {line}. Branches: {branch}.</p><p>{detail}</p>'
        '<p>Linux host, GCC/gcov, Debug. Scope: <code>src/core</code>, '
        '<code>src/data</code> and <code>src/render</code>. '
        'Platform frontends and native Classic behavior are outside these figures.</p>'
        '<p>This is the latest available successful main-run report; it may lag main. '
        'Coverage is a diagnostic, not a release gate or proof of correctness.</p>'
        '<p><a href="../">Poodle Earth</a> · '
        '<a href="https://github.com/jackwillis/poodle-earth/actions/workflows/checks.yml">Checks</a>'
        '</p></main></html>\n')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('destination', type=Path)
    parser.add_argument('--source', type=Path)
    parser.add_argument('--revision')
    parser.add_argument('--run-url')
    args = parser.parse_args()
    publish(args.destination, args.source, args.revision, args.run_url)
