# Toolchains and validation — 2026-11-02

| Target | Compiler / method | Current evidence |
| --- | --- | --- |
| Host GCC | Fedora GCC 16.2.1, C++20, ASan/UBSan, no exceptions/RTTI | 35/35 tests, including both Xvfb depths and quiet idle |
| Host clang | clang 22.1.8, C++20, no exceptions/RTTI | 35/35 tests |
| NetBSD/macppc G4 | Local cross GCC 12.5.0, -O2 -static for headless tests, scratch sysroot | App/terrain tests pass; replay hash and deliberate terrain pixels agree with host; measured base/refine costs |
| Mac OS 9 PowerPC | Retro68 GCC 16.1.0, -Os, classic non-Carbon Toolbox | Links and HFS packaging/fork checks pass; launch/render and scheduling smoke checks under Tiger Classic; native OS 9 acceptance open |
| 68k | Retro68 GCC 16.1.0 | Portable core compile probe only; no application/runtime feasibility claim |

## Compiler floor

The portable core and the front ends must build as C++20 with **GCC 12 and libstdc++ 12**, the
oldest toolchain here (the NetBSD/macppc cross GCC 12.5.0). The CI job "Host build with GCC 12
(NetBSD/macppc floor)" builds everything with Ubuntu 24.04's `g++-12` and runs the suite on every
pull request.

- Library or language features that first appear in GCC 13 or later stay out, for example
  `std::print`, `std::format`, `std::mdspan`, `std::flat_map`, deducing `this`, `static operator()`
  and `[[assume]]`.
- The C++23 features GCC 12 already has (`std::expected`, `std::to_underlying`, `std::unreachable`,
  `std::byteswap`, `if consteval`, multi-argument `operator[]`) would need `-std=c++2b`. They are
  deferred; adopting any of them is an owner decision, checked first with
  `STD=-std=c++2b tools/probe-retro68.sh` and a NetBSD cross-build.
- Raising the floor is an owner decision too, recorded here with the toolchain that needs it.

The current suite is enumerated by `ctest --test-dir build -N`; avoid treating historical counts as
current. The initial three-test bootstrap, original hardware runs and feature-probe history are
[archived](history/toolchain-bootstrap-20261101.md). `tools/probe-retro68.sh` guards the C++20 subset
on both classic toolchains after portable changes. No exceptions/RTTI, OS headers or clock reads
belong in the portable core; Retro68 formatting lacks %ll/%z. One reviewed text-trace formatter is
the portable stdio exception. Platform-specific sources use their actual cross-build for checking.

Host checks use CMake/Ninja, clang-format 22.1.8 and clang-tidy 22.1.8. Host lint excludes OS 9-only
sources; the actual Retro68 application build checks those against installed Multiversal interfaces.
The CI workflow is configured for GCC, clang, portability and edition size reports. Historical
run evidence is recorded in [docs/history/ci-issue-7.md](history/ci-issue-7.md); check GitHub Actions for the
current result rather than treating a dated report as a current status. Publishing is the owner's action.

Never compile on the G4. Cross-build locally, push under a new name, restore its executable bit and
run headless. Owner binaries tip3–tip7 and desktop display permissions are untouched. Earlier X11
builds were owner-tried; this pass claims headless correctness/performance and private host displays,
not real G4 submission/scanout, current GUI acceptance or OS 9 execution. See [terrain](terrain.md),
[scaling](perf/scaling.md), [size reports](floppy-size.md) and [OS 9 acceptance](os9-proof.md).

The [2026-11-04–05 scheduling audit](os9-scheduling.md) records current GCC host (40/40), focused sanitizer, Retro68 compile and Tiger Classic evidence; counts above describe earlier runs.
