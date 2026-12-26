# Release disc manifests

A release can ship one hybrid disc that serves Classic Mac OS, Linux and NetBSD. Each JSON file here
pins what goes on the disc of one release: the version, the source revision and its commit time, and
the name, size and SHA-256 of six files. [`tools/hybrid_disc.py`](../../tools/hybrid_disc.py) builds
and checks a disc from a manifest. The Classic-only image is separate; see
[os9-cd-image.md](../os9-cd-image.md).

| Manifest | SHA-256 of the manifest |
| --- | --- |
| `v0.1.5.json` | `426249b4f705dec463aae7b94bc24115f0a22862401f16be197b99934969e7b0` |
| `v0.1.6.json` | `6976d69c0344827402613070e2a3158086bc9742949c164ed60e686bdf68c40c` |

`v0.1.5.json` describes the files published with v0.1.5. That release's disc was made with the
one-off tool in [#366](https://github.com/jackwillis/poodle-earth/pull/366), which stays its record.

## Adding a release

1. Build the six packages from one pinned revision and check them. The owner approves those files.
2. Write the manifest by hand from the approved names, sizes and hashes. The tool does not write one
   and does not read a hash from the input folder. It refuses a file name that does not fit its
   place on the disc, so two swapped packages are caught. The NetBSD release is fixed in the tool.
3. Record the manifest's own SHA-256 with the approval, then add both to the table above and to
   `tests/test_hybrid_disc.py`. A manifest that has been used does not change.

A manifest here is a record. It does not approve a release.

## Building and checking

This needs Linux with `genisoimage`, `hfsutils`, `unar` and Git.

```sh
git worktree add --detach /tmp/disc-source REVISION
tools/hybrid_disc.py assemble --manifest docs/release-discs/vX.Y.Z.json --manifest-sha256 APPROVED \
  --repo /tmp/disc-source --inputs PACKAGES --image OneDisc.iso
tools/hybrid_disc.py verify --manifest docs/release-discs/vX.Y.Z.json --manifest-sha256 APPROVED \
  --repo /tmp/disc-source --inputs PACKAGES --image OneDisc.iso --evidence evidence.json
```

`verify` reads the ISO 9660 and HFS views back, compares every file with the pinned inputs, and
checks the application's two forks, its Finder identity and the disc's own `SHA256.TXT`. The
evidence file records the hashes of the manifest, the tool and the image. It must not exist
beforehand, so an old result cannot pass for a new one.

In the Mac view the packages, `START.TXT` and the notices have the type `TEXT` and creator `unix`, as on
the v0.1.5 disc. Open `POODLE.SIT` from StuffIt Expander, not by double-clicking it.

Two builds from the same files are not identical. genisoimage writes the clock and the staging
folder's change times into the image, and the order of the files on it can differ. So approve one
image by its SHA-256 and keep it; `verify` checks what is on it, not that a rebuild would match.

Passing does not show that a disc mounts, burns or runs. Those are native checks.
