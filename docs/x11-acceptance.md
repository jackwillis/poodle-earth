# External Linux/X11 acceptance (#272)

This is one border-toggle scenario for v0.1.4 — A Testable Earth (#232),
not a general GUI framework. It launches the unmodified application with
`--size 640x480`, discovers the real `Poodle Earth` window, reads its presented
pixels with XGetImage, sends `b`, checks the border disappears, then sends `b`
again and checks it returns. Existing C++ tests and trace replay remain separate.

## Oracle and input boundary

The oracle imports no application code, atlas, camera, framebuffer or stats.
It specifies a north-up orthographic view centred at 20N 0E, radius 192 pixels,
and independently projects three geographic samples along the straight Libya–Egypt
boundary at 25E, 23–25N. Each 5x5 neighbourhood must contain border-coloured
pixels before input and none after input. The colour is specified in display RGB
with three levels of tolerance for RGB565 expansion. This narrow area avoids
country/city label anchors, the Siwa bend and graticule lines. Sahara land and
Atlantic ocean colour predicates must also hold, preventing blank-window success.
These are feature predicates, not screenshot equality, changed-pixel or
pixel-stability assertions. A pass makes no claim that all refinement has settled.

The helper reuses the discovery/readback approach of `test_x11_country_names`
and KeyPress delivery used by the toolbar test. **XSendEvent proves application
handling of a delivered native KeyPress through presentation. It does not exercise
keyboard focus, server key routing, physical input, grabs or a window manager.**
Xvfb runs at depth 24 without a WM. Linux/X11 evidence does not qualify Classic
Mac OS, NetBSD or another frontend, and does not replace native release acceptance.

## Commands and evidence

```sh
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build -R '^x11_acceptance$' --output-on-failure
xvfb-run -a -e build/x11-mutations-xvfb.log -s '-screen 0 1000x700x24' \
  python3 tests/check_x11_acceptance_mutations.py \
  build/x11_acceptance_adapter build/x11-acceptance-mutations
```

Python uses a 20-second monotonic deadline per observation, 3-second helper
subprocess timeouts and bounded graceful quit/terminate/kill/reap. CTest has an
outer 90-second timeout. xvfb-run owns the private display and its teardown.
An assertion failure exits 1; setup, driver, early app exit and teardown failures
exit 2. Missing-window discovery is retried within the observation deadline.
The capture helper is a separate process, so a stuck Xlib request is bounded too.

`build/x11-acceptance/` contains result.json (expected/observed values, platform,
Python, revision, binary SHA-256 and application exit), application.log and PPM
window captures. PPM is an uncompressed RGB image readable by standard image
tools. Last capture is retained even on assertion failure. A display failure before
a window exists cannot produce a window capture; its Xvfb/application logs and
setup result distinguish it from a visual failure. CI uploads these files and the
CTest log on success and failure; GCC and clang artifacts have distinct names.
GitHub run metadata identifies the OS image, tools and exact tested commit.

The mutation command builds two real application regressions in a disposable
source copy, never editing the checkout: no-op ToggleBorders must fail the
post-`b` observation; zeroing every uploaded globe image must fail the initial
visible-content observation. Each must exit 1 at its specified phase, retain a
capture, and report an assertion failure; setup failure cannot count as a kill.
The output retains mutation text, build log, result/captures and kill receipts.
Build subprocesses and scenario subprocesses also have deadlines.

## Qualification record

Local Debian 13 x86-64, GCC 14 Release: application/helper build and 58/58 existing
non-X11 CTests passed. Workspace socket restrictions prevent a usable local Xvfb
display. Actual Linux GUI, mutation and sanitizer qualification is tracked at
PR #287 and #232 with immutable revision and CI links; no local GUI pass is claimed.

Known limits: one fixed scene, depth, style, border and input binding; labels could
move into the sampled corridor after future data/layout changes. Such a failure
requires reviewing captured evidence and the independent predicate. It is not
permission to replace the oracle with frame inequality or silently repin a screenshot.
