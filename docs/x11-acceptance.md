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
ctest --test-dir build -R '^x11_acceptance(_harness)?$' --output-on-failure
python3 tests/xvfb_run.py --screen 1000x700x24 --log build/x11-mutations-xvfb.log -- \
  python3 tests/check_x11_acceptance_mutations.py \
  build/x11_acceptance_adapter build/x11-acceptance-mutations
```

Python uses a 20-second monotonic deadline per observation, 3-second helper
subprocess timeouts and bounded graceful quit/terminate/kill/reap. CTest has an
outer 90-second timeout. `tests/xvfb_run.py` owns the private display and its teardown.
An assertion failure exits 1; setup, driver, early app exit and teardown failures
exit 2. Missing-window discovery is retried within the observation deadline; never
discovering a window is a setup failure, as is losing it after discovery. The
capture helper is a separate process, so a stuck Xlib request is bounded too.

SIGTERM sets a flag, checked before and after observations; it never raises inside
process construction. The scenario then keeps the last capture, closes and reaps
the application, writes an `interrupted` result and exits 143. Repeated SIGTERM
requests cannot interrupt teardown. An in-flight helper can take up to 3 seconds;
close can use a 3-second quit helper, a 3-second graceful wait, then 2-second waits
after terminate and kill. These component timeouts total at most about 13 seconds
after a request, plus scheduling and evidence I/O; they are not a hard elapsed-time
guarantee. SIGKILL, interpreter crashes and an orchestrator that kills the entire
process group/display before cleanup cannot guarantee a receipt or graceful reap.
The ordinary 90-second CTest budget remains the outer bound.

The standard-library `x11_acceptance_harness` test needs no X server. Small fake
application/adapter processes check setup classification and reaping, SIGTERM
during process construction and observation, and repeated SIGTERM during teardown.
It also exercises a real source copy containing nested tracked build inputs.

`build/x11-acceptance/` contains result.json (expected/observed values, platform,
Python, base revision/working-tree state, binary SHA-256 and application exit),
application.log and PPM window captures. PPM is an uncompressed RGB image readable by standard image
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
`base_revision` and `base_working_tree` describe the original checkout, not a clean
claim about the mutated source. Each `applied_mutation` records the source file's
SHA-256 before and after the edit, and the actual `mutated_binary_sha256`; the
scenario verifies that hash against the executable it launches. Ordinary runs
record `applied_mutation: null`. Missing Git metadata is reported as unknown, not
as an empty/clean working tree.

Source copying excludes `.git`, Python caches and only top-level `build*`
directories, preserving tracked inputs such as `tools/build-commit.txt`. Since
the disposable copy has no Git repository, its build marker is explicitly stamped
with the full base revision and commit epoch. The receipt records that separate
metadata override and its original/replacement hashes; `GLOBE_BUILD_COMMIT` is
unset for the copied build so it cannot override the stamp. The receipt also
records `--version` output and verifies that it contains the base revision. This
embedded revision identifies the baseline; the applied source mutation and
executable hash identify the regression being tested. Build subprocesses and
scenario subprocesses also have deadlines.

## Historical qualification (original PR #287)

The following describes the original PR, not qualification of later successors.
Local Debian 13 x86-64, GCC 14 Release: application/helper build and 58/58 existing
non-X11 CTests passed. Workspace socket restrictions prevent a usable local Xvfb
display. Actual Linux GUI, mutation and sanitizer qualification is tracked at
PR #287 and #232 with immutable revision and CI links; no local GUI pass is claimed.

Known limits: one fixed scene, depth, style, border and input binding; labels could
move into the sampled corridor after future data/layout changes. Such a failure
requires reviewing captured evidence and the independent predicate. It is not
permission to replace the oracle with frame inequality or silently repin a screenshot.

## Keys

`x11_keys` (in CTest) checks what key presses do and must not do: nothing quits by accident, Escape
backs out of one thing at a time, and a key pressed with Ctrl, Alt or Super is not the plain key, on the globe, the toolbar or in Find.
It sends events to the windows, so it cannot show which window the server or a window manager gives
the keyboard to, or what a keyboard layout types.

`tests/x11_live_keys.py` covers those with real key presses. Run it by hand after a change to keys
or focus; its header has the commands. It takes about a minute, needs libXtst, and is not in CTest,
because a window manager and layouts are not part of the ordinary build setup. Neither check says
whether the program is comfortable, or usable with assistive technology.
