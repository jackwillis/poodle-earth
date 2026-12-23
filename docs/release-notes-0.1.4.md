# Poodle Earth v0.1.4 — A Testable Earth

Published December 5, 2026. Download the files and `SHA256SUMS` from the [GitHub release](https://github.com/jackwillis/poodle-earth/releases/tag/v0.1.4).

Built from commit `563d5d8a87536bce95e69cbbb8490a4cc26d2809`. Verification records are in [#232](https://github.com/jackwillis/poodle-earth/issues/232).

## What's new

- CI now opens a real Linux/X11 application window and checks that the border keyboard command changes the displayed map correctly. The check samples the window against an independently specified expectation and keeps captures and logs. It fails if the border command is disabled or a blank globe is uploaded. The portable C++ tests and message trace replay remain.
- X11: a failed buffer allocation during resize keeps the current globe usable, and a later resize can succeed.
- X11: information cards and controls use the shared font roles, and city dots without a drawn label show a hover name.
- Selection is recorded in the application model and replayed. An aborted refinement cannot publish a completed frame. Country highlights reuse scratch storage. Empty trace views are rejected before copying.
- For development: tests run in parallel with private X servers, and CI adds diagnostic coverage and analysis reports.

## Downloads

| Platform | File | Installation |
| --- | --- | --- |
| PowerPC Classic Mac OS | `PoodleEarth-0.1.4-563d5d8.sit` or `-hfs.iso` | Expand with StuffIt Expander, or mount the CD image and copy the files with Finder. |
| Linux x86-64 | `poodle-earth-0.1.4-563d5d8-linux-x86_64.tar.gz` | Extract and follow `INSTALL.txt`. Requires X11 and glibc 2.34 or newer. |
| NetBSD 11.1 amd64 | `poodle-earth-0.1.4-NetBSD-11.1-amd64-linux-assembled.tgz` | `pkg_add`, then run `poodle-earth` under X11. |
| NetBSD 11.1 macppc | `poodle-earth-0.1.4-NetBSD-11.1-macppc-linux-assembled.tgz` | `pkg_add`, then run `poodle-earth` under X11. |

`SHA256SUMS` covers the other eight files. `RELEASE.json` describes the Classic files.

There are two source archives. `PoodleEarth-0.1.4-563d5d8-source.tar.gz` goes with the Classic downloads (on the CD: `Source.tar.gz` in Finder, `SOURCE.TGZ` in the ISO view). `poodle-earth-0.1.4-563d5d8-source.tar.gz` goes with the Linux archive. They hold the same files under different top-level directory names.

## Verification and limits

- **Classic Mac OS:** the owner reports that this candidate looks good on OS 9. The report does not give the machine or OS 9 point version, separate results for the CD route, or item-by-item checklist results.
- **Linux x86-64:** the downloaded binary passed the graphical acceptance check and trace smoke test under Xvfb. This covers delivered X events through to application presentation, not physical keyboard routing, focus, a window manager or a physical desktop.
- **NetBSD 11.1 amd64:** a CI guest installed, tested and removed the package. The workflow could not verify the guest disk image hash.
- **NetBSD 11.1 macppc:** cross-built and inspected only. This package has not been installed or run.
- X11 hover names and font roles are X11 features; this release does not claim feature parity between platforms.
- The Classic application has no `vers` resource, so Finder's Get Info does not show the version. The About box does.
- Known bugs stay tracked in [issues](https://github.com/jackwillis/poodle-earth/issues), including [#274](https://github.com/jackwillis/poodle-earth/issues/274) (malformed trace fixtures) and [#277](https://github.com/jackwillis/poodle-earth/issues/277) (smoke tests and application exit status).
