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
| Core state, selection, navigation | Unit and regression tests; generated message sequences with independently stated invariants; [trace replay tests](../tests/test_trace_replay.cpp). The click-contract property tests proposed in [#438](https://github.com/jackwillis/poodle-earth/pull/438) and lifecycle/workspace work in [#418](https://github.com/jackwillis/poodle-earth/pull/418), [#435](https://github.com/jackwillis/poodle-earth/pull/435) are further examples; check their status before using them. | Simulated adapters cannot prove native input or painting behavior. Count whether generated sequences reach the risky state. |
| Presenter, renderer, refactor | Match a trace and compare model state, render counters, approved-frame pixels and intermediate frames; [X11 lifecycle](../tests/test_x11_lifecycle.cpp), `x11_pixels_16`, `x11_pixels_24`, approved repaint and held-toggle tests. For experiments, see the [rendering protocol](research/rendering-experiment-program.md). | A settled image alone cannot detect an early upload, flicker or withheld frame. Equal output for a trace is not a general proof of equivalence. |
| Native input, focus, event ordering | [X11 external acceptance](../tests/test_x11_acceptance.py), [Find typing](../tests/test_x11_find_typing.cpp); exercise queued input without draining after each event, rapid actions while busy, focus changes, and relevant window managers ([#439](https://github.com/jackwillis/poodle-earth/pull/439), [#440](https://github.com/jackwillis/poodle-earth/pull/440)). | A virtual display, synthetic input or simulated busy turn cannot establish how often a human encounters a defect on real hardware. |
| Allocation, resize, resource refusal | Inject failures at each relevant allocation; [X11 resize](../tests/test_x11_resize.cpp) uses linker wrapping when available. Exercise both recovery and genuine refusal, including during refinement. Record peak as well as steady-state memory; compare against [window sizing issue](https://github.com/jackwillis/poodle-earth/issues/103). | A host allocator or memory model is not the Classic Memory Manager. |
| Performance, Classic and other targets | Matched `globe-bench` runs, [G4 benchmarks](g4-benchmark.md), [Classic replay and log judging](classic-trace-replay.md), [acceptance kit](../tools/classic-kit/README.md), [Retro68 probe](../tools/probe-retro68.sh), functional emulator runs where available. | Cross-builds prove compilation/linking as exercised; Systemless shows behavior under its Toolbox reimplementation, not Mac OS or G4 timing. Native speed, memory and legibility need owner-authorized target evidence. |
| Atlas packs and cartography | [Atlas production](../atlas/README.md): pinned inputs, builder tests, repeat builds and hashes, malformed-pack checks, coverage and identity audits. Compare matched maps across regions, zooms and rotations for density, hierarchy and legibility. [#447](https://github.com/jackwillis/poodle-earth/pull/447)–[#449](https://github.com/jackwillis/poodle-earth/pull/449) propose additional reproduction, curation and coverage tools. | Byte identity establishes reproducibility under tested inputs, not geographic truth, editorial quality, source rights or native rendering cost. |
| Release packages and media | [Release checklist](release-checklist.md), [disc manifests and readback](release-discs/README.md): check revision, hashes, files and forks; install and smoke-test the exact packages in guests or on authorized targets. | Archive readback is not a mount or launch test. A changed candidate does not automatically inherit earlier native acceptance. |

Use the diagnostics below (sanitizers, coverage, static analysis and bounded
fuzzing) when they address the changed code. Check which tests CMake actually
registered and which configurations CI actually ran; missing dependencies,
skipped jobs and setup failures are not passes.

### Making the evidence discriminating

- For a regression test, show that it fails on the old behavior and passes with
  the fix where practical. For mutation testing, start with a passing unchanged
  control, introduce a specific fault, and require the expected failure rather
  than any crash, wrong command line or setup failure.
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
