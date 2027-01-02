# Testing and code analysis

Host checks run on Linux. Classic Toolbox sources are outside the host build and
host clang-tidy/static analyzer/CodeQL extraction. Retro68 compile and package
checks are separate from native acceptance. See [CONTRIBUTING.md](../CONTRIBUTING.md)
and the release integration issue in the current
[milestone](https://github.com/jackwillis/poodle-earth/milestones).

## Existing checks

The `Checks` workflow runs GCC with ASan/UBSan, a separate Clang build, CTest,
clang-format and the configured clang-tidy checks. Trace replay, final-image tests,
X11 tests at both pixel depths and external visual acceptance cover different
contracts. The acceptance mutation controls alter the real application and require
specific visual failures; a setup or build failure does not count as a successful kill.

## Choosing verification

Start with the smallest test that can distinguish the intended behavior from a
regression. Use the current checkout's `CMakeLists.txt`, `ctest --test-dir build -N`
and [build instructions](../CONTRIBUTING.md#build-and-test) to discover runnable tests.
Add complementary evidence when the risk crosses a boundary the first test cannot
exercise. This is a menu of methods, not a checklist to run for every PR; the
owning issue, accepted ADRs and release checklist still govern acceptance.

| Change or risk | Useful verification and starting points | Evidence boundary |
| --- | --- | --- |
| Core state, selection, navigation | Unit and regression tests; generated message sequences with independently stated invariants; [trace replay tests](../tests/test_trace_replay.cpp). [Click contract](../tests/test_click_contract.cpp) shows generated clicks held to stated rules. Lifecycle sequences ([#418](https://github.com/jackwillis/poodle-earth/pull/418)) and [end states written by hand](#end-states-written-by-hand). Draft: workspace sequences in [#435](https://github.com/jackwillis/poodle-earth/pull/435). | Simulated adapters cannot prove native input or painting behavior. Count whether generated sequences reach the risky state. |
| Presenter, renderer, refactor | Match a trace and compare model state, render counters, approved-frame pixels and intermediate frames; [X11 lifecycle](../tests/test_x11_lifecycle.cpp), `x11_pixels_16`, `x11_pixels_24`, approved repaint and held-toggle tests. For experiments, see the [rendering protocol](research/rendering-experiment-program.md). For Classic: [the picture in the window](#the-picture-in-the-classic-window). | A settled image alone cannot detect an early upload, flicker or withheld frame. Equal output for a trace is not a general proof of equivalence. |
| Native input, focus, event ordering | [X11 external acceptance](../tests/test_x11_acceptance.py), [Find typing](../tests/test_x11_find_typing.cpp); exercise queued input without draining after each event, rapid actions while busy, focus changes, and relevant window managers ([event order](../tests/test_x11_event_order.cpp)). See also [real key presses](#real-key-presses-on-x11). | A virtual display, synthetic input or simulated busy turn cannot establish how often a human encounters a defect on real hardware. |
| Allocation, resize, resource refusal | Inject failures at each relevant allocation; [X11 resize](../tests/test_x11_resize.cpp) uses linker wrapping when available. Exercise both recovery and genuine refusal, including during refinement. Record peak as well as steady-state memory; compare against [window sizing issue](https://github.com/jackwillis/poodle-earth/issues/103). | A host allocator or memory model is not the Classic Memory Manager. |
| Performance, Classic and other targets | Matched `globe-bench` runs, [G4 benchmarks](g4-benchmark.md), [Classic replay and log judging](classic-trace-replay.md), [acceptance kit](../tools/classic-kit/README.md), [Retro68 probe](../tools/probe-retro68.sh), functional emulator runs where available. | Cross-builds prove compilation/linking as exercised; Systemless shows behavior under its Toolbox reimplementation, not Mac OS or G4 timing. Native speed, memory and legibility need owner-authorized target evidence. |
| Atlas packs and cartography | [Atlas production](../atlas/README.md): pinned inputs, builder tests, repeat builds and hashes, malformed-pack checks, coverage and identity audits. Compare matched maps across regions, zooms and rotations for density, hierarchy and legibility. [Matched pictures](../tools/visual_specimens.py) of settled X11 views, one trace for every program. [Rebuild every shipped pack](../atlas/research/reproduce_packs.py). Draft: coverage and city-ranking audits in [#449](https://github.com/jackwillis/poodle-earth/pull/449). | Byte identity establishes reproducibility under tested inputs, not geographic truth, editorial quality, source rights or native rendering cost. |
| Release packages and media | [Release checklist](release-checklist.md), [disc manifests and readback](release-discs/README.md): check revision, hashes, files and forks; install and smoke-test the exact packages in guests or on authorized targets. | Archive readback is not a mount or launch test. A changed candidate does not automatically inherit earlier native acceptance. |

Use the diagnostics below (sanitizers, coverage, static analysis and bounded
fuzzing) when they address the changed code. Check which tests CMake actually
registered and which configurations CI actually ran; missing dependencies,
skipped jobs and setup failures are not passes.

### Replay and window tools

Four different questions need different evidence. No tool below answers more than its own.

| Question | Evidence |
| --- | --- |
| Does a front end follow the shared code? | [Front end against host](#front-end-against-host) |
| Is the shared behavior itself right? | [End states written by hand](#end-states-written-by-hand) |
| Is the right picture in the native window, at the right time? | [The picture in the Classic window](#the-picture-in-the-classic-window), X11 pixel tests |
| Is it fast, readable and pleasant? | timing on the target machine; a person |

**On main** means that it is in `main`. The checks from #477, #480 and #483 described below were drafts
on 2026-12-28 and were merged on 2026-12-30, at `8d64630`, through
[#480](https://github.com/jackwillis/poodle-earth/pull/480) and
[#484](https://github.com/jackwillis/poodle-earth/pull/484). Being on `main` is not native acceptance:
none of them has been run on the G4. Using any of them is a choice, not a gate.

The `ctest` commands need a host build with tests, which is the default
([build instructions](../CONTRIBUTING.md#build-and-test)), and not one configured with
`GLOBE_BUILD_TESTS=OFF`. Without Python or Xvfb, CMake leaves out the checks that need them, so look for
the name in `ctest --test-dir build -N` first.

#### Classic trace replay

**On main.** A Classic timing build replays a trace alone, logs the run and quits.

- **Use it** when a Classic change needs a repeatable session, or the same input in two builds.
- **Run:** [one run](classic-trace-replay.md#one-run), then
  `tools/classic_timing_report.py LOG --revision HASH --trace TRACE --last`.
- **Needs:** podman for the cross-build; then a Mac, with the owner's permission, or an emulator.
- **Shows** that the session ran to its end, and how long its parts took on that machine.
  **Does not show** that it ended in the right place or that the picture was right.

#### Front end against host

**On main, from [#477](https://github.com/jackwillis/poodle-earth/pull/477).** The program logs the view, selection, look and layers at each
wait. `replay_outcome` works out the same facts from the same trace without a window.

- **Use it** when a change touches how a front end passes on input, picks, or carries out effects, and
  for any new front end.
- **Run:** `ctest --test-dir build -R x11_outcome`; for a Classic log, add `--outcome build/replay_outcome`
  to the report command above.
- **Needs:** Python and, for X11, Xvfb. For a Classic log, also podman and a run as above.
- **Shows** that the front end and the shared code agree. **Does not show** that they are right: both
  run the same `update()`. Of 16 faults put into `update()`, this comparison caught none.

#### End states written by hand

**On main, from #477.** Lines such as `#= selected Cairo` or `#= same view as wait 1` in a trace say what must
be true at that point. Every replay skips them as comments, so one trace serves all front ends.

- **Use it** when a change alters what the reader's action should lead to: selection, Find, turning,
  zoom, looks. Good for behavior that must mean the same everywhere.
- **Run:** `ctest --test-dir build -R replay_outcome`. Traces are in `tests/classic-replay/`; the known
  facts are listed in `tools/replay_expectations.py`.
- **Needs:** Python. No display.
- **Write** each fact from a map, the user guide or a decision, never from the program's output, and
  only if it holds at any window size.
- **Shows** that the shared behavior matches a statement made apart from the code. **Does not show**
  anything about pixels, timing or input that a trace cannot carry. All 16 faults above are caught now,
  but 14 were at first: the facts were extended after seeing the two misses. The 16 are examples we
  chose, not a measure of coverage.

#### The picture in the Classic window

**On main and experimental, from [#483](https://github.com/jackwillis/poodle-earth/pull/483).** With `check window`
in the trace, a timing build reads its own globe back from the window as checksums: at settled waits,
around an uncover, and around a Find choice.

- **Use it** when a change touches Classic drawing, repainting, held drags, Find or resizing.
- **Run:** replay `tests/classic-replay/windows.txt` in a timing build of each revision, then
  `tools/classic_window_check.py LOG --revision HASH --baseline OLD_LOG --baseline-revision OLD_HASH
  --trace tests/classic-replay/windows.txt`. Every argument is required, and the hashes are full ones.
- **Needs:** podman for the two builds; the same machine, depth and window for both runs; a Mac, with the
  owner's permission. Without a Mac, use the emulator run below.
- **The verdict is strict.** The trace fixes which 25 readings must be in each log, in which order. If one
  is missing, extra or of the wrong size, there is no verdict (exit status 2), also when both logs miss
  the same one. Any difference in the picture fails (1). No option accepts a difference.
- **Shows** that, at those 25 moments, covered pixels came back, nothing appeared too early, and both builds
  showed the same picture.
- **Does not show** what happened between the readings: a flicker, a picture that came late but before
  the next reading, or a slow resize. It reads the globe only, not the sidebar, menus or other
  windows, and in 16-bit color, so a smaller difference in color is lost. It cannot see a mistake both
  builds make. Reading takes time, so the times of such a run are not performance evidence.

#### Classic without a Mac

**On main, from #483.** `tools/replay-in-emulator.sh SYSTEMLESS SIT_PACK APPLICATION TRACE LOG` runs the real
application in Systemless, a free re-implementation of the Mac Toolbox.

- **Use it** first, before asking for time on a Mac.
- **For the picture in the window:** `tools/classic_window_rehearsal.py SYSTEMLESS SIT_PACK --candidate
  BUILD --revision HASH --baseline OLD_BUILD --baseline-revision OLD_HASH`. `BUILD` is a
  `build-os9-floppy` folder of a timing build from a clean tree. The script checks that, runs both
  builds itself and judges them as above, with one exception: this emulator draws a size box line that
  the program clips away, so the script accepts that one row. It takes builds, not logs, so the
  exception cannot be used for a log from a Mac.
- **After changing the check itself, or how Classic repaints:**
  `tests/check_classic_window_faults.py SYSTEMLESS SIT_PACK` puts five faults into the program, one at a
  time, and requires each to be caught. It clones and builds the last commit, so commit first; it
  refuses to run with uncommitted changes. It makes seven cross-builds, which takes minutes.
- **Needs:** Linux, podman, bubblewrap (`bwrap`), a Systemless 0.146.0 binary (not in this repository),
  and `sit-pack`, built with Rust: `cargo build --release --locked --manifest-path
  tools/sit-pack/Cargo.toml`.
- **Shows** that our code runs, ends in the right state and asks for the right drawing. **Does not
  show** what Mac OS does, or any speed. A pass here is not native acceptance.

#### Real key presses on X11

**On main, from [#480](https://github.com/jackwillis/poodle-earth/pull/480).** `x11_keys`, in CTest, sends key events to the windows,
Find included. `tests/x11_live_keys.py`, run by hand, presses keys through the X server.

- **Use it** when a change touches keys, shortcuts, focus or Escape. Use the live script when focus, a
  window manager or a keyboard layout is involved.
- **Run:** `ctest --test-dir build -R x11_keys`; for the live script,
  `python3 tests/xvfb_run.py --screen 1100x900x24 -- python3 tests/x11_live_keys.py build/poodle-earth
  --wm openbox --layouts us,de,fr,ru`.
- **Needs:** Xvfb; for the live script also libXtst, and openbox and `setxkbmap` for those options.
- **Shows** what a key does, and which window gets it, also with Ctrl, Alt or Super held.
  **Does not show** that the program is comfortable, or that it works with assistive technology.

The accessibility reference and reader journeys added in [#482](https://github.com/jackwillis/poodle-earth/pull/482) say which
interaction rules to check. The journeys state end states as meaning, so parts of them can become
hand-written end states above.

### Making the evidence discriminating

- For a regression test, show that it fails on the old behavior and passes with
  the fix where practical. For mutation testing, start with a passing unchanged
  control, introduce a specific fault, and require the expected failure rather
  than any crash, wrong command line or setup failure. If you extend a test after seeing
  what it missed, report the first result too.
- Derive expected results from the user task, a contract or an independent
  calculation, not only the implementation. Seek independent review for
  high-risk behavior; more seeds cannot correct a mistaken oracle.
- For comparisons, pin the revision, build, inputs (including trace, pack, seed
  and time when relevant), viewport and settings. Keep the control unchanged.
  Compare distributions and counts as appropriate, not just one favorable
  timing. Decide the verdict and rerun rules before accepting measured results.
- Record exact commands, platforms, outcomes and omissions on the owning issue
  or PR. Distinguish host tests, cross-builds, virtual displays, functional
  emulation, guest installation, and native hardware acceptance. Keep artifact
  identity and evidence attached; do not replace an inconclusive result with
  a pass or change a gate to make the evidence fit.

## Coverage

Use a separate GCC build from sanitizers:

```sh
cmake -S . -B build-coverage -G Ninja -DCMAKE_BUILD_TYPE=Debug -DGLOBE_COVERAGE=ON
cmake --build build-coverage
ctest --test-dir build-coverage --output-on-failure
mkdir -p coverage-report
gcovr --root . --filter 'src/(core|data|render)/' \
  --json-summary coverage-report/summary.json \
  --html-details coverage-report/index.html build-coverage
```

CI pins gcovr 8.9 and saves tool versions, tested revision, counts and timing in
`gcc-host-coverage`. The Pages workflow publishes the latest non-expired artifact
from a successful `Checks` push run on main in this repository. PR and fork reports
are never selected. Site-only deployments also retrieve that report, so they do not
silently erase coverage. If none exists, badges say unavailable; invalid provenance
fails publication. Artifact retention can make old reports unavailable.

The public landing page identifies the revision and links to the dated workflow
run. Figures may lag main and depend on compiler and build configuration. There is
no percentage threshold or change to required checks. Missing branches guide
investigation; they are not a requirement to write a test for every line.

## Static analyzer trial

The separate `Analysis diagnostics` workflow uses Ubuntu's Clang/clang-tidy 18 to
trial `clang-analyzer-*`, leaving the existing required clang-tidy policy intact:

```sh
cmake -S . -B build-analyzer -G Ninja -DCMAKE_CXX_COMPILER=clang++-18 -DGLOBE_BUILD_TESTS=OFF
cmake --build build-analyzer
git ls-files -z 'src/*.cpp' ':!:src/platform/os9/*' | \
  xargs -0 clang-tidy-18 -p build-analyzer --checks='-*,clang-analyzer-*' --warnings-as-errors='*'
```

Warnings make the diagnostic step fail and remain in its artifact; the job is
non-blocking during the trial. Review each finding rather than broadly suppressing
warnings or treating a green workflow badge as proof of no findings.

## CodeQL

`CodeQL` manually builds the host application and portable libraries, then uploads
C/C++ security analysis to GitHub code scanning and a SARIF artifact. It does not
analyze native Classic execution. Start with the default query suite; report and
triage findings before expanding queries or making checks required.

The CodeQL CLI/engine uses [GitHub's separate terms](https://github.com/github/codeql-cli-binaries/blob/main/LICENSE.md),
which permit this public open-source repository's analysis; it is not part of the
application's FOSS compiler toolchain or a dependency of building Poodle Earth.
GCC, Clang and clang-tidy remain usable without CodeQL. GitHub may require repository
code-scanning setup/permissions before uploads work; report a setup failure rather
than describing an absent scan as passed.

## Bounded trace fuzzing

Install Clang and its compiler-rt/libFuzzer development runtime, then run:

```sh
CXX=clang++ tools/fuzz-trace.sh build-fuzz 30
```

The script builds only the trace implementation and fuzz target with libFuzzer,
ASan and UBSan. Its first bound is a 30-second fuzz budget; each input has a
2-second timeout, a 1,024-byte maximum and a 512 MB RSS limit. CI also bounds the
whole job to ten minutes. Seeds are synthetic trace commands. The mutable corpus,
logs, revision and crash inputs are retained as artifacts; binaries are not committed.

The target checks parser safety and canonical parse/format/parse stability. It does
not execute commands, prove replay equivalence or replace the trace unit tests. It
uses a backed empty view; #319 separately tests the null-data default empty view.
The initial target is intentionally limited to trace input. Pack-reader fuzzing
remains separate work under #165.

Reproduce a saved crashing input with the matching revision and toolchain:

```sh
build-fuzz/fuzz-trace path/to/crash-input
```

The analyzer, CodeQL and fuzz jobs are non-blocking diagnostics with explicit
failure evidence. They do not alter branch protection or release acceptance.
