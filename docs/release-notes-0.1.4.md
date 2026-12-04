# Poodle Earth v0.1.4 — A Testable Earth

**Unpublished candidate.** Integration and exact revision, artifact checksums,
verification and owner acceptance are tracked in [#232](https://github.com/jackwillis/poodle-earth/issues/232).
The latest published release remains [v0.1.3](https://github.com/jackwillis/poodle-earth/releases/tag/v0.1.3).

## Changes

Poodle Earth now checks a real Linux/X11 application window in CI to verify that
a keyboard command changes the displayed map correctly. The external scenario
samples visible borders against an independent oracle and retains captures,
expected/observed results and logs. Deliberately disabling the border command or
uploading a blank globe must fail the scenario. Existing portable C++ tests and
low-level message trace replay remain separate regression foundations.

The supporting X11 changes preserve the current globe when resize allocation
fails, apply font roles to controls and cards, and show hover names for city dots
whose labels are not drawn. Selection now lives in the application model and
trace replay. Refinement distinguishes completion from abort, and country
highlights retain reusable scratch storage. Blank trace views are rejected safely.
GCC host coverage is optional instrumentation; its automatic CI diagnostic is
non-blocking and has no percentage threshold.

## Qualification and limits

Linux/Xvfb checks delivered native events through application presentation. They
do not qualify physical keyboard routing, focus, a window manager or Classic Mac
presentation. X11 hover names and role-font chrome are X11 features; this patch
makes no cross-frontend parity claim.

Classic compilation and packaging, emulator/guest execution and genuine hardware
acceptance are distinct. Current candidate results and remaining checks belong
in #232 and the [release checklist](release-checklist.md); historical acceptance of
v0.1.3 does not qualify this candidate. A same-generation refinement abort was
exercised by injection in host tests. No natural production trigger for that
specific abort is known.

The navigation experiment in #312 remains disposable research. No navigation UI,
history, identity/data migration, PoodleScripts or tours are added. Shipping traces
retain the six-token and 200-byte limits.

## Artifacts and source

Use the candidate record in #232 to identify each exact archive, corresponding
source revision and SHA-256. Classic StuffIt and hybrid-CD installation follow the
bundled ReadMe. Linux and NetBSD packages require their own candidate qualification;
previous-release downloads are not candidate artifacts. No tag, publication or
new platform-support claim follows from this preparation.
