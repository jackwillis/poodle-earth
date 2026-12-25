#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""Check the approved-manifest rules, then build and read back a disc of synthetic files."""
import copy
import hashlib
import json
from pathlib import Path
import shutil
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import hybrid_disc as disc
from macbinary_rename import crc16_xmodem
from package_cd import file_macbinary, hybrid_partition

MANIFESTS = ROOT / "docs" / "release-discs"
# The approved v0.1.5 manifest. A committed manifest does not change; a new release adds a file.
APPROVED = {"v0.1.5.json": "426249b4f705dec463aae7b94bc24115f0a22862401f16be197b99934969e7b0"}


def sha256(raw):
    return hashlib.sha256(raw).hexdigest()


class ManifestTest(unittest.TestCase):
    def setUp(self):
        self.good = json.loads((MANIFESTS / "v0.1.5.json").read_text(encoding="utf-8"))

    def load(self, data, approved=None):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "manifest.json"
            path.write_bytes(json.dumps(data).encode())
            return disc.load_manifest(path, approved or sha256(path.read_bytes()))

    def test_committed_manifests_are_the_approved_ones(self):
        self.assertEqual({p.name for p in MANIFESTS.glob("*.json")}, set(APPROVED))
        for name, approved in APPROVED.items():
            manifest = disc.load_manifest(MANIFESTS / name, approved)
            self.assertEqual(name, f"v{manifest.version}.json")
            self.assertEqual(tuple(manifest.inputs), disc.ALIASES)

    def test_rejects_a_manifest_that_was_not_approved(self):
        for approved in ("0" * 64, "", APPROVED["v0.1.5.json"].upper()):
            with self.assertRaisesRegex(ValueError, "not the approved one"):
                disc.load_manifest(MANIFESTS / "v0.1.5.json", approved)

    def test_rejects_malformed_manifests(self):
        self.load(self.good)  # the unedited copy loads, so each edit below is what fails
        classic = "CLASSIC/POODLE.SIT"

        def edited(change):
            data = copy.deepcopy(self.good)
            change(data)
            return data

        def entry(**fields):
            return lambda d: d["files"][classic].update(fields)
        cases = {
            "not an object": [],
            "other schema": edited(lambda d: d.update(schema=2)),
            "true for schema 1": edited(lambda d: d.update(schema=True)),
            "extra field": edited(lambda d: d.update(note="x")),
            "missing field": edited(lambda d: d.pop("revision")),
            "version of the files differs": edited(lambda d: d.update(version="0.1.6")),
            "short version": edited(lambda d: d.update(version="0.1")),
            "numeric version": edited(lambda d: d.update(version=0.1)),
            "short revision": edited(lambda d: d.update(revision="adc7b35")),
            "text time": edited(lambda d: d.update(source_date_epoch="1797301318")),
            "true for time": edited(lambda d: d.update(source_date_epoch=True)),
            "missing file": edited(lambda d: d["files"].pop(classic)),
            "unknown file": edited(lambda d: d["files"].update({"EXTRA.TGZ": d["files"][classic]})),
            "path in filename": edited(entry(filename="../PoodleEarth-0.1.5-adc7b35.sit")),
            "other version in filename": edited(entry(filename="PoodleEarth-0.1.4-adc7b35.sit")),
            "empty file": edited(entry(bytes=0)),
            "upper-case hash": edited(entry(sha256="A" * 64)),
            "extra entry field": edited(entry(url="x")),
            "repeated file": edited(entry(
                filename=self.good["files"]["SOURCE.TGZ"]["filename"])),
        }
        for label, data in cases.items():
            with self.subTest(label), self.assertRaises(ValueError):
                self.load(data)


@unittest.skipUnless(
    all(shutil.which(tool) for tool in ("genisoimage", "isoinfo", "hmount", "hls", "hcopy", "humount")),
    "requires the Linux CD toolchain",
)
class DiscTest(unittest.TestCase):
    def test_roundtrip_and_rejection(self):
        epoch = 1794632136
        payloads = {alias: f"payload of {alias}\n".encode() * 200 for alias in disc.ALIASES}
        payloads.update({name: f"{name} text\n".encode() for name in disc.NOTICES})
        payloads["START.TXT"] = b"Start here\n"
        payloads["SHA256.TXT"] = "".join(
            f"{sha256(raw)}  {name}\n" for name, raw in sorted(payloads.items())).encode()
        classic = {name: f"{name} text\r".encode() for name in disc.CLASSIC_FILES}
        classic["Source.tar.gz"] = payloads["SOURCE.TGZ"]
        data, resource = b"unique application data" * 9, b"unique resource fork" * 9
        manifest = disc.Manifest("9.8.7", "a" * 40, epoch, {}, "b" * 64)

        def build(image, work):
            work.mkdir()
            disc.assemble(image, work, payloads, classic, data, resource, file_macbinary,
                          crc16_xmodem, epoch)

        def check(image, work, **changed):
            work.mkdir()
            given = {"payloads": payloads, "classic": classic, "data": data, "resource": resource, **changed}
            return disc.verify(image, work, partition=hybrid_partition, crc=crc16_xmodem,
                               manifest=manifest, **given)

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            image = root / "disc.iso"
            build(image, root / "a")
            original = image.read_bytes()
            with self.assertRaisesRegex(ValueError, "already exists"):
                build(image, root / "c")

            report = check(image, root / "d")
            self.assertEqual((report["version"], report["manifest_sha256"]), ("9.8.7", "b" * 64))
            self.assertEqual(report["sha256"], sha256(original))
            self.assertEqual(report["hfs_files"]["Poodle Earth"]["resource_sha256"], sha256(resource))

            # An image that is not what the inputs say is refused.
            other = {**payloads, "START.TXT": b"Start there\n"}
            for n, changed in enumerate(({"payloads": other}, {"data": data[:-1] + b"?"},
                                         {"resource": resource[:-1] + b"?"},
                                         {"classic": {**classic, "ReadMe": b"?"}})):
                with self.subTest(changed=list(changed)), self.assertRaises(ValueError):
                    check(image, root / f"input{n}", **changed)
            for label, before, after in (
                ("payload", b"payload of LINUX", b"payload of LINUS"),
                ("resource fork", resource, bytes(len(resource))),
                ("Finder creator", b"APPLPdlE", b"APPLBAD!"),
            ):
                self.assertIn(before, original)
                damaged = root / "damaged.iso"
                damaged.write_bytes(original.replace(before, after))
                with self.subTest(label), self.assertRaises(ValueError):
                    check(damaged, root / label)


if __name__ == "__main__":
    unittest.main()
