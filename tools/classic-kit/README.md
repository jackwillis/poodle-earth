# The Mac OS 9 acceptance kit

These are the sources of the kit for a short acceptance session on a real Mac. The kit holds a
timing build that replays traces by itself ([how replay works](../../docs/classic-trace-replay.md)),
instructions, and scripts that judge the returned logs. [instructions.md](instructions.md) becomes
the kit's README and holds the rules.

## Make a kit

In a clean checkout of the revision to test, with podman and a Rust toolchain:

```sh
GLOBE_TIMING_TITLE=ON tools/build-os9.sh --floppy
cargo build --release --locked --manifest-path tools/sit-pack/Cargo.toml --target-dir SOMEWHERE
tools/classic-kit/make-kit.sh SOMEWHERE/release/sit-pack OUTPUT
```

`make-kit.sh` refuses a changed checkout, and a build that is stale, dirty or not a timing build.
The same inputs give the same files. `host/build-info.txt` in the kit names the Retro68 image.

## What belongs in Git

Traces (`tests/classic-replay/`), these texts and these scripts. Not kits, archives, applications or
returned logs: a kit is a test snapshot, not a release, and a returned log describes one person's
machine. Report results on the owning issue.

`tests/test_classic_kit.py` makes a kit from a stand-in build and judges logs from the host model of
the replay. It does not run the application.
