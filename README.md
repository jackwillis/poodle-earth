# Poodle Earth

**An offline globe atlas for Classic Macs, Linux and NetBSD.**

Turn the Earth, explore countries and cities, and switch between a biome-colored map and shaded relief. Poodle Earth draws its globe in software and keeps its compact atlas on your computer. No account, network connection or GPU is required to explore it.

[**Download v0.1.4**](https://github.com/jackwillis/poodle-earth/releases/tag/v0.1.4) · [Website](https://jackwillis.github.io/poodle-earth/) · [User guide](docs/user-guide.md) · [Changelog](CHANGELOG.md)

![Poodle Earth showing the Map look and information sidebar on a Classic Mac desktop](site/images/os9-hero-map.png)

*Power Mac G4, bare Mac OS 9.2.2, November 17, 2026; development build `110a197`. This capture predates the country labels in v0.1.2. [Screenshot provenance](docs/images/os9/README.md).*

## Explore

- **Turn and zoom:** drag the globe, recenter or navigate with the keyboard.
- **Read the landscape:** choose biome-colored **Map** or elevation-shaded **Relief**.
- **Discover places:** select countries and cities for information cards; country labels appear when the globe settles.
- **Add context:** toggle borders, latitude/longitude lines and the day/night boundary.
- **Measure and orient:** find great-circle distances and bearings, with a compass, scale and metric or imperial units.

Built for older computers first, Poodle Earth has a portable C++20 core and native Classic Macintosh and Unix/X11 frontends. The Classic application uses the Macintosh Toolbox and QuickDraw directly.

## Download and run

The current published release is **v0.1.4**. Its [release page](https://github.com/jackwillis/poodle-earth/releases/tag/v0.1.4) contains downloads, source archives and checksums.

**A Testable Earth** adds hover names for unlabeled city dots, clearer information-card typography and more resilient resizing to the Unix/X11 edition. Independent graphical checks now exercise the Linux application alongside the existing C++ tests and trace replay. [Read what's new](docs/release-notes-0.1.4.md).

| Platform | Download and installation |
| --- | --- |
| **Classic Mac OS, PowerPC** | StuffIt archive or hybrid CD image. Expand the `.sit` with StuffIt Expander, or mount the ISO and copy the application and accompanying files with Finder. The owner reports that v0.1.4 looks good on Mac OS 9. |
| **Linux x86-64, X11** | Portable archive; requires glibc 2.34 or newer. Follow the included `INSTALL.txt`. |
| **NetBSD 11.1, X11** | Separate amd64 and macppc packages; install the matching `.tgz` with `pkg_add`. The v0.1.4 macppc package has not been installed or run. |

Classic copies need to preserve resource forks and Finder information. The application has a **24 MB preferred / 12 MB minimum** memory setting and is PowerPC-only. Earlier development builds were smoke-tested in emulation back to System 7.1.2; that does not certify the current release on every earlier system. See the [user guide](docs/user-guide.md) and [v0.1.4 release notes](docs/release-notes-0.1.4.md).

## Build and contribute

On Linux or NetBSD, install a C++20 compiler, CMake, Ninja, Python 3 and X11 development libraries. Install Xvfb and xauth to run graphical tests without a desktop.

```sh
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
./build/poodle-earth
```

Launching the application requires an X display. Classic builds use [Retro68 and separate tooling](docs/toolchain.md). Start with [CONTRIBUTING.md](CONTRIBUTING.md) for development and contribution guidance. Bug reports and geographic corrections are welcome.

The shared core follows an Elm-inspired **Model / Msg / update / Effects** loop. A CPU renderer produces the globe; native frontends deliver events and present it. Modern-host Python tools prepare the geographic resources; Python is not required by the installed atlas. See the [architecture overview](docs/architecture.md), [atlas production guide](atlas/README.md) and [documentation index](docs/README.md).

## Testing and code analysis

[![Checks](https://github.com/jackwillis/poodle-earth/actions/workflows/checks.yml/badge.svg?branch=main)](https://github.com/jackwillis/poodle-earth/actions/workflows/checks.yml)
[![Portable core line coverage](https://jackwillis.github.io/poodle-earth/coverage/badge.svg)](https://jackwillis.github.io/poodle-earth/coverage/)
[![Portable core branch coverage](https://jackwillis.github.io/poodle-earth/coverage/branches.svg)](https://jackwillis.github.io/poodle-earth/coverage/)

| Check | What it tells us | Results |
| --- | --- | --- |
| **C++ tests and trace replay** | Check core behavior, data readers and deterministic rendering against recorded scenarios. | [Checks](https://github.com/jackwillis/poodle-earth/actions/workflows/checks.yml) |
| **External graphical acceptance** | Launches the real X11 app under Xvfb, delivers a native event and independently inspects captured window pixels. Deliberate application regressions must fail. | Checks logs and X11 artifacts |
| **ASan and UBSan** | Detect memory errors and undefined behavior along paths exercised by host tests. | GCC host job in Checks |
| **Compiler warnings and clang-tidy** | Check suspicious code, selected bug-prone patterns and performance issues. clang-format checks formatting. | Host build, lint and tests in Checks |
| **Clang static analyzer** | Explores possible execution paths in host sources, beyond the paths tests execute. Separate diagnostic trial. | [Analysis logs](https://github.com/jackwillis/poodle-earth/actions/workflows/analysis.yml) |
| **CodeQL** | Searches the compiled C++ host application for security-relevant patterns. Separate diagnostic. | [Code scanning](https://github.com/jackwillis/poodle-earth/security/code-scanning) · [Workflow](https://github.com/jackwillis/poodle-earth/actions/workflows/codeql.yml) |
| **Bounded fuzzing** | Mutates trace-parser input under ASan/UBSan, checking crashes and stable canonical formatting for 30 seconds per run. | Analysis logs, corpus and failure artifacts |
| **Line and branch coverage** | Measures exercised code in `src/core`, `src/data` and `src/render` using GCC/gcov. No percentage threshold. | [Browse coverage by file](https://jackwillis.github.io/poodle-earth/coverage/report/index.html) · [Tested revision and scope](https://jackwillis.github.io/poodle-earth/coverage/) |
| **Cross-builds and packaging** | Check target compilation and package construction, including Retro68. | [All workflows](https://github.com/jackwillis/poodle-earth/actions) |

The coverage badges describe the latest available successful **main** report, which may lag the current commit. Analysis and fuzzing are diagnostics, not additional release gates. Their introduction and initial run status are tracked in [#325](https://github.com/jackwillis/poodle-earth/issues/325); a missing result is not a pass. [Run the checks locally](docs/testing-and-analysis.md).

Host checks and cross-builds do not replace native acceptance on Classic Mac OS. The X11 acceptance test exercises application handling of a delivered `XSendEvent` key event; it does not test physical input, keyboard focus or server key routing. Test counts and coverage percentages are evidence about a particular build, not a guarantee of correctness.

## What is in the atlas?

The built-in atlas combines **[Natural Earth](https://www.naturalearthdata.com/)** coastlines and boundaries, **[NOAA NCEI ETOPO 2022](https://www.ncei.noaa.gov/products/etopo-global-relief-model)** elevation and bathymetry, **[Wikidata](https://www.wikidata.org/)** places, and adapted **[RESOLVE Ecoregions](https://ecoregions.world/)** biome classes.

The data are simplified for older computers: the current atlas contains **304 city points**, coarse terrain and generalized borders. Small islands, some countries and many cities are missing; there are no street maps. Boundaries are cartographic references, not statements about political status.

See the [complete credits and license notices](data/DATA-CREDITS.txt), [source provenance](data/SOURCES.md) and [data licensing policy](docs/licensing-policy.md). Geographic datasets retain their own licenses; Poodle Earth code is **GNU GPL, version 3 or later**.

## Where next?

- **v0.1.5 — One Disc, Many Systems:** planning a shared hybrid disc for the Classic Mac, Linux and NetBSD packages, with platform-specific acceptance. [Follow the release planning](https://github.com/jackwillis/poodle-earth/milestone/10).
- **v0.2 — The Atlas on the Map:** clearer labels, discovery and geographic navigation.
- **Later:** richer offline geography, regional editions and additional platforms where practical and tested.

The [roadmap](https://github.com/jackwillis/poodle-earth/issues/212), [milestones](https://github.com/jackwillis/poodle-earth/milestones) and [issues](https://github.com/jackwillis/poodle-earth/issues) track work in progress. Plans can change; unreleased features are not included in the published downloads.

Poodle Earth draws inspiration from classic Macintosh atlases, [NetBSD](https://www.netbsd.org/), [KDE Marble](https://marble.kde.org/), [NASA WorldWind](https://worldwind.arc.nasa.gov/) and [Kiwix](https://www.kiwix.org/). It is an independent project, learning from the work of many others.
