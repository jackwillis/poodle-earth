#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""Look for private details and broken links before the repository or a tarball ships.

This repository is public and source archives are distributed, so everything tracked ships.
The check is a pattern scan, not a secret scanner: run a dedicated one over Git history before
a release. Reads files only; never writes, never uses the network.

    tools/check_public_hygiene.py                 # tracked files in the working tree
    tools/check_public_hygiene.py --links         # also check relative links in tracked *.md
    tools/check_public_hygiene.py --archive X.tar.gz   # scan a built source archive instead
    tools/check_public_hygiene.py --stdin < draft.md   # check text before posting it to GitHub

Private names that no generic pattern can recognise, such as a machine's host name, can be
listed one per line in the untracked file `.git/info/private-names` (lines starting with # are
comments). Every mode also reports those names as whole words, ignoring case.

Exit status is 0 when nothing is found and 1 otherwise.
"""
import argparse
from pathlib import Path
import posixpath
import re
import subprocess
import sys
import tarfile

PRIVATE_IPV4 = re.compile(
    r"\b(?:10\.\d{1,3}|192\.168|172\.(?:1[6-9]|2\d|3[01]))\.\d{1,3}\.\d{1,3}\b")
HOME_PATH = re.compile(r"(?:/home|/Users)/([A-Za-z0-9._-]+)/")
EMAIL = re.compile(r"\b[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[A-Za-z]{2,}\b")
PRIVATE_KEY = re.compile(r"BEGIN [A-Z ]*PRIVATE KEY")

# Placeholder accounts used by CI images and documentation examples.
GENERIC_HOME_NAMES = {"user", "username", "runner", "you", "name", "example", "me", "builder"}
GENERIC_EMAIL_DOMAINS = {"example.com", "example.org", "invalid", "users.noreply.github.com"}
GENERIC_EMAIL_LOCALS = {"noreply"}

# Files that legitimately describe these patterns or carry third-party text.
SKIPPED_PREFIXES = ("third_party/",)
SKIPPED_FILES = {"tools/check_public_hygiene.py", "tests/test_public_hygiene.py"}
MEMO_PATH = re.compile(r"(^|/)(memo|handoff|session)[-_][^/]*\.(md|txt)$", re.IGNORECASE)
AGENTS_DIR_ALLOWED = {"docs/agents/codex.md"}
# Archived records that predate the rule. Reviewed 2026-11-29: no private strings. Whether they
# stay public is the owner's decision; this list only stops them hiding new problems.
SESSION_FILE_ALLOWED = {
    "atlas/reports/session-handoff-2026-11-08.md",
    "docs/history/handoff-20261101.md",
    "docs/history/handoff-through-2026-11-07.md",
}


def read_private_names(path):
    """Return the names listed in a private-names file, or none if it does not exist."""
    try:
        lines = Path(path).read_text(encoding="utf-8").splitlines()
    except FileNotFoundError:
        return ()
    names = (line.strip() for line in lines)
    return tuple(name for name in names if name and not name.startswith("#"))


def private_names_path(root):
    """Return where `.git/info/private-names` lives for this checkout (shared by worktrees)."""
    out = subprocess.run(["git", "-C", str(root), "rev-parse", "--git-path", "info/private-names"],
                         capture_output=True, text=True)
    if out.returncode != 0:
        return None
    return Path(root) / out.stdout.strip()


def name_pattern(names):
    if not names:
        return None
    alternatives = "|".join(re.escape(name) for name in sorted(names, key=len, reverse=True))
    return re.compile(rf"(?<![\w.-])(?:{alternatives})(?![\w-])", re.IGNORECASE)


def scan_text(name, text, names=()):
    """Return (line number, rule, excerpt) findings for one file's text."""
    found = []
    private = name_pattern(names)
    for number, line in enumerate(text.splitlines(), 1):
        if private:
            for match in private.finditer(line):
                found.append((number, "private-name", match.group(0)))
        for match in PRIVATE_IPV4.finditer(line):
            found.append((number, "private-ip", match.group(0)))
        for match in HOME_PATH.finditer(line):
            if match.group(1).lower() not in GENERIC_HOME_NAMES:
                found.append((number, "home-path", match.group(0)))
        if "ftp://" in line:
            found.append((number, "ftp-url", "ftp://"))
        if PRIVATE_KEY.search(line):
            found.append((number, "private-key", "BEGIN ... PRIVATE KEY"))
        for match in EMAIL.finditer(line):
            local, _, domain = match.group(0).partition("@")
            if domain.lower() in GENERIC_EMAIL_DOMAINS or local.lower() in GENERIC_EMAIL_LOCALS:
                continue
            found.append((number, "email", match.group(0)))
    return found


def check_name(name):
    """Return rule names for files that should not be committed at all."""
    if name.startswith("docs/agents/") and name not in AGENTS_DIR_ALLOWED:
        return [("agent-session-file", "only standing tool notes belong in docs/agents/")]
    if MEMO_PATH.search(name) and name not in SESSION_FILE_ALLOWED:
        return [("agent-session-file", "memos, handoffs and session logs stay out of the repo")]
    return []


def tracked_files(root):
    out = subprocess.run(["git", "-C", str(root), "ls-files", "-z"], check=True,
                         capture_output=True).stdout
    return [p for p in out.decode().split("\0") if p]


def decode(data):
    if b"\0" in data[:4096]:
        return None
    return data.decode("utf-8", errors="replace")


def skipped(name):
    return name in SKIPPED_FILES or name.startswith(SKIPPED_PREFIXES)


def scan_tree(root, names=()):
    findings = []
    for name in tracked_files(root):
        if skipped(name):
            continue
        findings += [(name, 0, rule, why) for rule, why in check_name(name)]
        path = Path(root) / name
        if not path.is_file():
            continue
        text = decode(path.read_bytes())
        if text is not None:
            findings += [(name, n, rule, ex) for n, rule, ex in scan_text(name, text, names)]
    return findings


def scan_archive(archive, names=()):
    findings = []
    with tarfile.open(archive) as tar:
        for member in tar:
            if not member.isfile():
                continue
            name = member.name.split("/", 1)[-1]
            if skipped(name):
                continue
            findings += [(name, 0, rule, why) for rule, why in check_name(name)]
            text = decode(tar.extractfile(member).read())
            if text is not None:
                findings += [(name, n, rule, ex) for n, rule, ex in scan_text(name, text, names)]
    return findings


LINK = re.compile(r"\]\(([^)#\s]+)(?:#[^)]*)?\)")
FENCE = re.compile(r"```.*?```", re.DOTALL)


def scan_links(root):
    findings = []
    for name in tracked_files(root):
        if not name.endswith(".md"):
            continue
        path = Path(root) / name
        if not path.is_file():
            continue
        text = FENCE.sub("", path.read_text(encoding="utf-8", errors="replace"))
        for target in LINK.findall(text):
            if re.match(r"[a-z][a-z0-9+.-]*:", target):
                continue
            resolved = posixpath.normpath(posixpath.join(posixpath.dirname(name), target))
            if not (Path(root) / resolved).exists():
                findings.append((name, 0, "broken-link", target))
    return findings


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--root", default=".", help="repository root (default: current directory)")
    parser.add_argument("--links", action="store_true", help="also check relative Markdown links")
    parser.add_argument("--archive", help="scan this .tar.gz source archive instead of the tree")
    parser.add_argument("--stdin", action="store_true",
                        help="scan text read from standard input, such as a draft GitHub comment")
    parser.add_argument("--names", help="private-names file (default: .git/info/private-names)")
    args = parser.parse_args(argv)

    names_file = args.names or private_names_path(args.root)
    names = read_private_names(names_file) if names_file else ()
    if args.stdin:
        findings = [("<stdin>", n, rule, ex) for n, rule, ex in scan_text("<stdin>", sys.stdin.read(), names)]
    elif args.archive:
        findings = scan_archive(args.archive, names)
    else:
        findings = scan_tree(args.root, names)
    if args.links and not args.archive and not args.stdin:
        findings += scan_links(args.root)
    for name, line, rule, detail in findings:
        where = f"{name}:{line}" if line else name
        print(f"{where}: {rule}: {detail}")
    print(f"{len(findings)} finding(s)")
    return 1 if findings else 0


if __name__ == "__main__":
    sys.exit(main())
