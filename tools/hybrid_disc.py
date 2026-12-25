#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""Assemble, or independently read back, a hybrid disc from the files an approved manifest pins.

The manifest is JSON: the version, the source revision and its commit time, and the name, size and
SHA-256 of each of the six input files. --manifest-sha256 is the hash recorded with the approval.
This tool never writes a manifest or takes a checksum from the input directory.
See docs/release-discs/README.md."""
import argparse
from datetime import datetime, timezone
import hashlib
import json
import os
import re
from pathlib import Path, PurePosixPath
import struct
import subprocess
import sys
import tempfile
from typing import NamedTuple


BLOCK = 2048
CD_LIMIT = 332800 * BLOCK
ALIASES = ("CLASSIC/POODLE.SIT", "LINUX/X86_64/POODLE.TGZ", "NETBSD/AMD64/POODLE.TGZ",
           "NETBSD/MACPPC/POODLE.TGZ", "SOURCE.TGZ", "SOURCE/UNIXSRC.TGZ")
# The name each file must have, so that a manifest with two entries swapped is refused. VERSION is the
# manifest's; REV is the start of its revision. START.TXT names the same NetBSD release.
NETBSD = "11.1"
FILENAMES = dict(zip(ALIASES, (
    r"PoodleEarth-VERSION-(?P<rev>REV)\.sit",
    r"poodle-earth-VERSION-(?P<rev>REV)-linux-x86_64\.tar\.gz",
    r"poodle-earth-VERSION-NetBSD-NETBSD-amd64(-[a-z-]+)?\.tgz",
    r"poodle-earth-VERSION-NetBSD-NETBSD-macppc(-[a-z-]+)?\.tgz",
    r"PoodleEarth-VERSION-(?P<rev>REV)-source\.tar\.gz",
    r"poodle-earth-VERSION-(?P<rev>REV)-source\.tar\.gz")))
NOTICES = {
    "NOTICES/LICENSE.TXT": "LICENSE",
    "NOTICES/DATACRED.TXT": "data/DATA-CREDITS.txt",
    "NOTICES/LANDCLAS.TXT": "data/LANDCLASS-NOTICE.txt",
}
CLASSIC_FILES = {
    "ReadMe": ("README.TXT", b"TEXTttxt"),
    "License (1 of 2)": ("LICENSE1.TXT", b"TEXTttxt"),
    "License (2 of 2)": ("LICENSE2.TXT", b"TEXTttxt"),
    "DataCredit": ("DATACRED.TXT", b"TEXTttxt"),
    "Source Notes": ("SRCNOTES.TXT", b"TEXTttxt"),
    "Source.tar.gz": ("SOURCE.TGZ", b"GzipSITx"),
}
ENV = {**os.environ, "LC_ALL": "C", "TZ": "UTC"}


class Manifest(NamedTuple):
    version: str
    revision: str
    epoch: int
    inputs: dict  # disc alias -> (filename, bytes, sha256), in ALIASES order
    sha256: str   # of the manifest file itself


def digest(raw):
    return hashlib.sha256(raw).hexdigest()


def require(condition, message):
    if not condition:
        raise ValueError(message)


def run(*args, env=ENV, **kwargs):
    return subprocess.run(args, check=True, env=env, **kwargs)


def matches(pattern, value):
    return isinstance(value, str) and re.fullmatch(pattern, value) is not None


def names_its_file(alias, name, version, revision):
    """Whether a filename is the right kind of file for its place on the disc."""
    pattern = FILENAMES[alias].replace("-NetBSD-NETBSD-", f"-NetBSD-{re.escape(NETBSD)}-")
    pattern = pattern.replace("VERSION", re.escape(version)).replace("REV", "[0-9a-f]{7,40}")
    found = re.fullmatch(pattern, name) if isinstance(name, str) else None
    return found is not None and revision.startswith(found.groupdict().get("rev") or "")


def positive(value):
    return type(value) is int and value > 0  # bool is an int subclass


def load_manifest(path, approved):
    raw = path.read_bytes()
    require(digest(raw) == approved, "manifest is not the approved one")
    data = json.loads(raw)
    require(isinstance(data, dict)
            and set(data) == {"schema", "version", "revision", "source_date_epoch", "files"}
            and type(data["schema"]) is int and data["schema"] == 1, "unexpected manifest fields")
    version, revision, epoch = data["version"], data["revision"], data["source_date_epoch"]
    require(matches(r"\d+\.\d+\.\d+", version) and matches(r"[0-9a-f]{40}", revision) and positive(epoch),
            "invalid manifest version, revision or time")
    files = data["files"]
    require(isinstance(files, dict) and set(files) == set(ALIASES),
            "manifest does not cover the disc layout")
    inputs = {}
    for alias in ALIASES:  # the order START.TXT lists them in
        entry = files[alias]
        require(isinstance(entry, dict) and set(entry) == {"filename", "bytes", "sha256"},
                f"unexpected fields: {alias}")
        name, size, sha256 = entry["filename"], entry["bytes"], entry["sha256"]
        require(names_its_file(alias, name, version, revision) and positive(size)
                and matches(r"[0-9a-f]{64}", sha256), f"invalid manifest entry: {alias}")
        inputs[alias] = (name, size, sha256)
    require(len({sha256 for _, _, sha256 in inputs.values()}) == len(ALIASES), "repeated input file")
    return Manifest(version, revision, epoch, inputs, approved)


def git(repo, *args):
    return run("git", "-C", repo, *args, capture_output=True).stdout


def check_repo(repo, manifest):
    """Require the clean checkout of the pinned revision. Its helpers are imported only after this."""
    require(git(repo, "rev-parse", "HEAD").decode().strip() == manifest.revision, "wrong helper revision")
    require(not git(repo, "status", "--porcelain"), "dirty helper checkout")
    require(int(git(repo, "show", "-s", "--format=%ct", manifest.revision)) == manifest.epoch,
            "manifest time is not the commit time")


def disc_inputs(repo, inputs, work, manifest):
    payloads = {}
    for alias, (filename, size, sha256) in manifest.inputs.items():
        raw = (inputs / filename).read_bytes()
        require(len(raw) == size and digest(raw) == sha256, f"manifest input mismatch: {filename}")
        payloads[alias] = raw
        print(f"input OK {sha256}  {filename}")
    for alias, path in NOTICES.items():
        payloads[alias] = git(repo, "show", f"{manifest.revision}:{path}")

    # A fresh independent StuffIt extraction supplies the reference Classic files.
    sit = work / manifest.inputs["CLASSIC/POODLE.SIT"][0]
    sit.write_bytes(payloads["CLASSIC/POODLE.SIT"])
    unpack = work / "unpacked"
    run("unar", "-q", "-forks", "visible", "-o", unpack, sit)
    ref = unpack / sit.stem
    data = (ref / "Poodle Earth").read_bytes()
    require(data.startswith(b"Joy!peffpwpc") and manifest.revision.encode() in data
            and manifest.version.encode() + b"\0" in data,
            "Classic executable is not the pinned PowerPC build")
    sidecar = (ref / "Poodle Earth.rsrc").read_bytes()
    require(sidecar.startswith(bytes.fromhex("0005160700020000")), "expected AppleDouble fork extraction")
    count = struct.unpack_from(">H", sidecar, 24)[0]
    entries = dict((k, (off, size)) for k, off, size in
                   (struct.unpack_from(">III", sidecar, 26 + 12 * i) for i in range(count)))
    require(all(off + size <= len(sidecar) for off, size in entries.values()), "invalid AppleDouble bounds")
    off, size = entries[9]
    require(size >= 32 and sidecar[off:off + 10] == b"APPLPdlE\0\0", "Classic Finder metadata mismatch")
    off, size = entries[2]
    resource = sidecar[off:off + size]
    require(bool(resource), "Classic resource fork is empty")

    classic = {name: (ref / name).read_bytes() for name in tuple(CLASSIC_FILES)[:4]}
    require(classic["ReadMe"].replace(b"\r", b"\n") == git(repo, "show", f"{manifest.revision}:os9/ReadMe.txt"),
            "Classic ReadMe differs from pinned source")
    require((classic["License (1 of 2)"] + classic["License (2 of 2)"]).replace(b"\r", b"\n")
            == payloads["NOTICES/LICENSE.TXT"], "split Classic GPL license differs")
    require(classic["DataCredit"].replace(b"\r", b"\n") == payloads["NOTICES/DATACRED.TXT"],
            "Classic data and land-class notices differ")

    start = [f"Poodle Earth {manifest.version} - One Disc, Many Systems",
             f"Source revision: {manifest.revision}", "",
             "Classic Mac: copy Poodle Earth in the HFS view with Finder and open the copy,",
             "or expand CLASSIC/POODLE.SIT with StuffIt Expander. See ReadMe.",
             "Linux: extract LINUX/X86_64/POODLE.TGZ and see INSTALL.txt in the archive.",
             f"NetBSD {NETBSD}: use NETBSD/AMD64 or NETBSD/MACPPC and install with pkg_add.",
             "Classic source is Source.tar.gz in HFS (SOURCE.TGZ in ISO 9660).",
             "Linux and both NetBSD packages share SOURCE/UNIXSRC.TGZ.",
             "Notices are in NOTICES/ and the packages. SHA256.TXT uses ISO 9660 paths.",
             "Use the matching architecture and copy packages to writable storage.", "",
             "Disc aliases, original filenames, matching source and manifest SHA-256:"]
    for i, (alias, (filename, size, sha256)) in enumerate(manifest.inputs.items()):
        source = "SOURCE.TGZ" if i == 0 else "SOURCE/UNIXSRC.TGZ" if i < 4 else "corresponding source archive"
        start.extend((f"{alias} - {size} bytes", f"  File: {filename}", f"  Source: {source}", f"  SHA-256: {sha256}"))
    payloads["START.TXT"] = ("\n".join(start) + "\n").encode("ascii")
    payloads["SHA256.TXT"] = "".join(f"{digest(raw)}  {name}\n" for name, raw in sorted(payloads.items())).encode("ascii")
    classic["Source.tar.gz"] = payloads["SOURCE.TGZ"]
    classic_source, unix_source = (manifest.inputs[name][2] for name in ("SOURCE.TGZ", "SOURCE/UNIXSRC.TGZ"))
    classic["Source Notes"] = (f"Poodle Earth {manifest.version} - corresponding source\r\r"
                               f"Revision: {manifest.revision}\r"
                               f"Classic: Source.tar.gz (ISO 9660: SOURCE.TGZ)\rSHA-256: {classic_source}\r"
                               f"Linux and NetBSD: SOURCE/UNIXSRC.TGZ\rSHA-256: {unix_source}\r"
                               "See START.TXT and NOTICES for filenames and notices.\r").encode("ascii")
    return payloads, classic, data, resource


def assemble(image, work, payloads, classic, data, resource, wrap, crc, epoch):
    require(not image.exists(), f"output already exists: {image}")
    stage = work / "root"
    stage.mkdir()
    for path, raw in payloads.items():
        if path == "SOURCE.TGZ":
            continue
        target = stage / path
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(raw)
    for name, raw in classic.items():
        alias, finder = CLASSIC_FILES[name]
        (stage / alias).write_bytes(wrap(name, raw, epoch, finder))
    app = bytearray(wrap("Poodle Earth", data, epoch, b"APPLPdlE"))
    struct.pack_into(">I", app, 87, len(resource))
    struct.pack_into(">H", app, 124, crc(app[:124]))
    (stage / "HFSAPP.BIN").write_bytes(app + resource + bytes(-len(resource) % 128))
    for path in (stage, *stage.rglob("*")):
        os.utime(path, (epoch, epoch))
    output = work / "candidate.iso"
    run("genisoimage", "-quiet", "-hfs", "-part", "--macbin", "-no-desktop", "-hide", "HFSAPP.BIN",
        "-V", "POODLE_EARTH", "-hfs-volid", "Poodle Earth", "-o", output, stage)
    # Match the pinned non-bootable CD helper's normalization of the unused descriptor tail.
    with output.open("r+b") as stream:
        descriptor = stream.read(12)
        require(descriptor.startswith(b"ER\x02\x00"), "unexpected cdrkit driver descriptor")
        stream.write(bytes(512 - len(descriptor)))
    require(output.stat().st_size <= CD_LIMIT, "output exceeds declared CD-R capacity")
    output.replace(image)


def iso_tree(image):
    """Read ISO 9660 directory records directly, with no staged files or cdrkit writer APIs."""
    require(len(image) % BLOCK == 0 and len(image) <= CD_LIMIT, "invalid image size or CD-R capacity")
    pvd = image[16 * BLOCK:17 * BLOCK]
    require(pvd[:7] == b"\x01CD001\x01", "missing ISO 9660 primary descriptor")

    def both(raw, offset, size):
        first = int.from_bytes(raw[offset:offset + size], "little")
        other = int.from_bytes(raw[offset + size:offset + 2 * size], "big")
        require(first == other, "ISO little- and big-endian fields disagree")
        return first

    sectors = both(pvd, 80, 4)
    require(both(pvd, 128, 2) == BLOCK and 16 < sectors <= len(image) // BLOCK, "invalid ISO volume extent")
    require(pvd[40:72].rstrip() == b"POODLE_EARTH", "wrong ISO volume ID")
    entries, directories, visited = {}, set(), set()

    def walk(record, prefix):
        start, length = both(record, 2, 4) * BLOCK, both(record, 10, 4)
        require(0 < length <= len(image) - start and start not in visited, "invalid or repeated ISO directory")
        visited.add(start)
        for block in range(start, start + length, BLOCK):
            offset, limit = block, min(block + BLOCK, start + length)
            while offset < limit and image[offset]:
                size = image[offset]
                require(size >= 34 and offset + size <= limit, "invalid ISO directory record")
                rec = image[offset:offset + size]
                offset += size
                name = rec[33:33 + rec[32]]
                if name in (b"\0", b"\x01"):
                    continue
                require(len(name) == rec[32] and rec[1] == rec[26] == rec[27] == 0 and not rec[25] & 0x80,
                        "unexpected ISO extent encoding")
                decoded = name.decode("ascii")
                if rec[25] & 2:
                    require(";" not in decoded, "unexpected ISO directory version")
                    path = prefix + decoded
                    require(path not in directories and path not in entries, f"duplicate ISO directory {path}")
                    directories.add(path)
                    walk(rec, path + "/")
                else:
                    require(decoded.endswith(";1"), f"unexpected ISO file version {decoded}")
                    path = prefix + decoded[:-2]
                    begin, nbytes = both(rec, 2, 4) * BLOCK, both(rec, 10, 4)
                    require(path not in entries and path not in directories and begin + nbytes <= sectors * BLOCK,
                            f"duplicate or out-of-bounds ISO file {path}")
                    entries[path] = image[begin:begin + nbytes]

    walk(pvd[156:190], "")
    return entries, directories, sectors


def parent_dirs(paths):
    return {str(parent) for name in paths for parent in PurePosixPath(name).parents if str(parent) != "."}


def hfs_tree(image, work, expected, partition):
    """Read the HFS view with hfsutils: each expected file as MacBinary, both forks."""
    disk = work / "verify.hfs"
    disk.write_bytes(partition(image))
    disk.chmod(0o444)
    env = {**ENV, "HOME": str(work)}  # hfsutils keeps its mounted volume there
    mounted = run("hmount", disk, env=env, capture_output=True, text=True).stdout
    try:
        require(mounted.startswith('Volume name is "Poodle Earth" (locked)\n'), "wrong or writable HFS volume")
        # A folder is listed by name in its parent, then as a ":PATH:" heading over its own entries.
        listing = run("hls", "-1aR", ":", env=env, capture_output=True, text=True).stdout
        names, directories, prefix = [], set(), ""
        for line in filter(None, listing.splitlines()):
            if line.startswith(":"):
                prefix = line[1:].replace(":", "/")
                directories.add(prefix.rstrip("/"))
            else:
                names.append(prefix + line)
        files = set(names) - directories
        require(len(names) == len(set(names)) and directories <= set(names) and files == set(expected)
                and directories == parent_dirs(expected),
                f"HFS layout differs: files={sorted(files)}, directories={sorted(directories)}")
        extracted = {}
        for i, name in enumerate(expected):
            path = work / f"hfs-{i}.bin"
            run("hcopy", "-m", ":" + name.replace("/", ":"), path, env=env)
            extracted[name] = path.read_bytes()
        return extracted
    finally:
        run("humount", env=env)


def verify(image, work, payloads, classic, data, resource, partition, crc, manifest):
    raw = image.read_bytes()
    iso, iso_dirs, sectors = iso_tree(raw)
    expected_iso = {**payloads, **{CLASSIC_FILES[name][0]: contents for name, contents in classic.items()}}
    require(set(iso) == set(expected_iso) and iso_dirs == parent_dirs(expected_iso),
            f"ISO layout differs: files={sorted(iso)}, directories={sorted(iso_dirs)}")
    listing = run("isoinfo", "-i", image, "-f", capture_output=True, text=True).stdout.splitlines()
    require(set(listing) == {f"/{name};1" for name in iso} | {f"/{name}" for name in iso_dirs}
            and len(listing) == len(iso) + len(iso_dirs), "isoinfo and independent ISO reader disagree")
    for name, contents in expected_iso.items():
        require(iso[name] == contents, f"ISO readback bytes differ: {name}")

    expected_hfs = {name: contents for name, contents in payloads.items() if name != "SOURCE.TGZ"}
    expected_hfs.update(classic)
    expected_hfs["Poodle Earth"] = data
    hfs = hfs_tree(raw, work, expected_hfs, partition)
    reports = {}
    for name, expected in expected_hfs.items():
        copy = hfs[name]
        finder_type, creator = copy[65:69].decode("mac_roman"), copy[69:73].decode("mac_roman")
        dlen, rlen = struct.unpack_from(">II", copy, 83)
        flags, locked = copy[73] << 8 | copy[101], copy[81] & 1
        require(copy[2:2 + copy[1]].decode("mac_roman") == name.split("/")[-1]
                and crc(copy[:124]) == struct.unpack_from(">H", copy, 124)[0], f"MacBinary metadata differs: {name}")
        require(copy[128:128 + dlen] == expected and dlen == len(expected), f"HFS readback bytes differ: {name}")
        result = {"bytes": dlen, "sha256": digest(expected), "finder_type": finder_type,
                  "finder_creator": creator, "finder_flags": f"0x{flags:04x}"}
        if name == "Poodle Earth":
            resource_start = 128 + (dlen + 127) // 128 * 128
            require(finder_type == "APPL" and creator == "PdlE" and flags == 0 and not locked
                    and rlen == len(resource) and copy[resource_start:resource_start + rlen] == resource,
                    "Classic application resource fork or Finder identity differs")
            result.update(resource_bytes=rlen, resource_sha256=digest(resource))
        else:
            require(rlen == 0, f"unexpected resource fork on {name}")
            if name in CLASSIC_FILES:
                require(copy[65:73] == CLASSIC_FILES[name][1], f"legacy Finder metadata differs: {name}")
        reports[name] = result

    # Validate the disk's own portable checksum index against both views.
    checks = {}
    for line in iso["SHA256.TXT"].decode("ascii").splitlines():
        checksum, path = line.split("  ", 1)
        require(path not in checks and path in iso, f"unexpected checksum path {path}")
        checks[path] = checksum
        include = "Source.tar.gz" if path == "SOURCE.TGZ" else path
        require(checksum == digest(iso[path]) == reports[include]["sha256"], f"embedded checksum differs: {path}")
    require(set(checks) == set(payloads) - {"SHA256.TXT"}, "checksum index does not cover the approved layout")
    return {"filename": image.name, "bytes": len(raw), "sha256": digest(raw), "sectors": len(raw) // BLOCK,
            "iso_volume_sectors": sectors, "capacity_bytes": CD_LIMIT, "capacity_sectors": CD_LIMIT // BLOCK,
            "headroom_bytes": CD_LIMIT - len(raw), "source_revision": manifest.revision,
            "manifest_sha256": manifest.sha256, "version": manifest.version,
            "tooling_sha256": digest(Path(__file__).read_bytes()), "source_date_epoch": manifest.epoch,
            "verified_utc": datetime.now(timezone.utc).isoformat(),
            "iso_directories": sorted(iso_dirs), "hfs_directories": sorted(parent_dirs(expected_hfs)),
            "iso_files": {name: {"bytes": len(contents), "sha256": digest(contents)} for name, contents in sorted(iso.items())},
            "hfs_files": dict(sorted(reports.items())), "embedded_checksum_entries": checks}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("assemble", "verify"))
    parser.add_argument("--manifest", type=Path, required=True)
    parser.add_argument("--manifest-sha256", required=True)
    parser.add_argument("--repo", type=Path, required=True)
    parser.add_argument("--inputs", type=Path, required=True)
    parser.add_argument("--image", type=Path, required=True)
    parser.add_argument("--evidence", type=Path)
    args = parser.parse_args()
    if args.evidence and args.mode == "assemble":
        parser.error("--evidence belongs to verify; assemble checks nothing")
    # An old file here would look like the result of a check that fails.
    require(not (args.evidence and args.evidence.exists()), f"evidence already exists: {args.evidence}")
    manifest = load_manifest(args.manifest, args.manifest_sha256)
    check_repo(args.repo, manifest)
    sys.dont_write_bytecode = True
    sys.path.insert(0, str(args.repo / "tools"))
    from package_cd import file_macbinary, hybrid_partition
    from macbinary_rename import crc16_xmodem

    with tempfile.TemporaryDirectory(dir=args.image.parent) as temp:
        work = Path(temp)
        payloads, classic, data, resource = disc_inputs(args.repo, args.inputs, work, manifest)
        if args.mode == "assemble":
            assemble(args.image, work, payloads, classic, data, resource, file_macbinary, crc16_xmodem,
                     manifest.epoch)
            print(f"assembled {args.image.name}")
            return
        result = verify(args.image, work, payloads, classic, data, resource, hybrid_partition, crc16_xmodem,
                        manifest)
        if args.evidence:
            args.evidence.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
        print(f"Verified {len(result['hfs_files'])} HFS files, {len(result['iso_files'])} ISO files, "
              f"{len(result['embedded_checksum_entries'])} embedded checksums, Classic forks and Finder metadata.")
        print(f"{result['bytes']} bytes, {result['sectors']} / {result['capacity_sectors']} sectors")
        print(f"{result['sha256']}  {result['filename']}")


if __name__ == "__main__":
    main()
