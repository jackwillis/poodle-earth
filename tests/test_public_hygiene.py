# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""Unit tests for tools/check_public_hygiene.py. Run: python3 -m unittest tests/test_public_hygiene.py"""
import contextlib
import io
from pathlib import Path
import subprocess
import sys
import tarfile
import tempfile
import unittest
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))
import check_public_hygiene as hygiene  # noqa: E402


def rules(text):
    return [rule for _, rule, _ in hygiene.scan_text("f.md", text)]


class ScanText(unittest.TestCase):
    def test_flags_private_addresses(self):
        for ip in ("192.168.1.2", "10.0.0.5", "172.16.4.1", "172.31.255.1"):
            self.assertEqual(rules(f"host {ip} here"), ["private-ip"], ip)

    def test_ignores_public_and_version_like_numbers(self):
        for text in ("8.8.8.8", "172.32.0.1", "version 1.2.3.4", "0.1.3"):
            self.assertEqual(rules(text), [], text)

    def test_flags_home_paths_but_not_placeholders(self):
        self.assertEqual(rules("/home/jack/scratch"), ["home-path"])
        self.assertEqual(rules("/Users/somebody/x"), ["home-path"])
        self.assertEqual(rules("/home/runner/work /home/user/src"), [])

    def test_flags_ftp_keys_and_real_emails(self):
        self.assertEqual(rules("ftp://host/x"), ["ftp-url"])
        self.assertEqual(rules("-----BEGIN RSA PRIVATE KEY-----"), ["private-key"])
        self.assertEqual(rules("write to someone@gmail.com"), ["email"])

    def test_allows_noreply_and_example_addresses(self):
        for addr in ("noreply@anthropic.com", "a@example.com", "123+x@users.noreply.github.com"):
            self.assertEqual(rules(addr), [], addr)

    def test_reports_line_numbers(self):
        self.assertEqual(hygiene.scan_text("f", "ok\n192.168.0.1")[0][0], 2)


class CheckName(unittest.TestCase):
    def test_blocks_new_agent_files_but_not_standing_notes(self):
        self.assertTrue(hygiene.check_name("docs/agents/memo-2026-11-29-x.md"))
        self.assertTrue(hygiene.check_name("docs/agents/anything.md"))
        self.assertFalse(hygiene.check_name("docs/agents/codex.md"))

    def test_blocks_handoff_named_files_except_archived_ones(self):
        self.assertTrue(hygiene.check_name("docs/handoff-new.md"))
        self.assertFalse(hygiene.check_name("docs/history/handoff-20261101.md"))


class PrivateNames(unittest.TestCase):
    def test_matches_whole_words_ignoring_case(self):
        found = hygiene.scan_text("f", "ran on Gamma, then gamma.local\ngammaray stays", ("gamma",))
        self.assertEqual([(n, rule) for n, rule, _ in found],
                         [(1, "private-name"), (1, "private-name")])

    def test_no_names_means_no_name_findings(self):
        self.assertEqual(hygiene.scan_text("f", "ran on gamma"), [])

    def test_reads_names_skipping_comments_and_blanks(self):
        with tempfile.TemporaryDirectory() as d:
            path = Path(d) / "private-names"
            path.write_text("# hosts\n\ngamma\n  delta-box  \n")
            self.assertEqual(hygiene.read_private_names(path), ("gamma", "delta-box"))
            self.assertEqual(hygiene.read_private_names(Path(d) / "missing"), ())


class Stdin(unittest.TestCase):
    def run_stdin(self, text, names=None):
        with tempfile.TemporaryDirectory() as d:
            argv = ["--stdin", "--root", d]
            if names is not None:
                path = Path(d) / "names"
                path.write_text(names)
                argv += ["--names", str(path)]
            out = io.StringIO()
            with mock.patch("sys.stdin", io.StringIO(text)), contextlib.redirect_stdout(out):
                status = hygiene.main(argv)
            return status, out.getvalue()

    def test_flags_a_draft_comment(self):
        status, out = self.run_stdin("System: NetBSD gamma 11.1\nstaged at 10.1.2.3\n", "gamma\n")
        self.assertEqual(status, 1)
        self.assertIn("<stdin>:1: private-name: gamma", out)
        self.assertIn("<stdin>:2: private-ip: 10.1.2.3", out)

    def test_clean_draft_passes(self):
        status, out = self.run_stdin("System: NetBSD 11.1 macppc, staged and read back\n", "gamma\n")
        self.assertEqual(status, 0)
        self.assertIn("0 finding(s)", out)


class TreeAndArchive(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.root = Path(self.dir.name)
        subprocess.run(["git", "init", "-q", str(self.root)], check=True)

    def tearDown(self):
        self.dir.cleanup()

    def add(self, name, text):
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text)
        subprocess.run(["git", "-C", str(self.root), "add", name], check=True)

    def test_tree_scan_and_link_check(self):
        self.add("a.md", "see [b](b.md) and [gone](gone.md) and ![x](https://e.org/x.png)")
        self.add("b.md", "clean")
        self.add("c.txt", "at 192.168.9.9")
        self.assertEqual([f[2] for f in hygiene.scan_tree(self.root)], ["private-ip"])
        self.assertEqual([f[3] for f in hygiene.scan_links(self.root)], ["gone.md"])

    def test_tree_scan_reads_untracked_private_names(self):
        self.add("a.md", "built on Gamma")
        info = self.root / ".git" / "info"
        info.mkdir(parents=True, exist_ok=True)
        (info / "private-names").write_text("gamma\n")
        names = hygiene.read_private_names(hygiene.private_names_path(self.root))
        self.assertEqual([f[2] for f in hygiene.scan_tree(self.root, names)], ["private-name"])
        self.assertEqual(hygiene.scan_tree(self.root), [])

    def test_archive_scan_strips_top_directory(self):
        archive = self.root / "src.tar.gz"
        (self.root / "n.txt").write_text("/home/jack/x")
        with tarfile.open(archive, "w:gz") as tar:
            tar.add(self.root / "n.txt", arcname="proj-1.0/docs/agents/memo-a.md")
        found = hygiene.scan_archive(archive)
        self.assertEqual(sorted(f[2] for f in found), ["agent-session-file", "home-path"])
        self.assertEqual(found[0][0], "docs/agents/memo-a.md")


if __name__ == "__main__":
    unittest.main()
