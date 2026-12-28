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
