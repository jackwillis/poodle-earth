# Poodle Earth

**An offline globe atlas for Classic Macs, Linux and NetBSD.**

Turn the Earth, explore countries and cities, and switch between a biome-colored map and shaded relief. Poodle Earth draws its globe in software and keeps its compact atlas on your computer. No account, network connection or GPU is required to explore it.

[**Download the multi-system CD image**](https://github.com/jackwillis/poodle-earth/releases/download/v0.1.5/PoodleEarth-0.1.5-adc7b35-OneDisc-rebuilt.iso) · [Standalone downloads](#download-and-run) · [Website](https://jackwillis.github.io/poodle-earth/) · [User guide](docs/user-guide.md) · [Changelog](CHANGELOG.md)

![Poodle Earth showing the Map look and information sidebar on a Classic Mac desktop](site/images/os9-hero-map.png)

*Power Mac G4, bare Mac OS 9.2.2, November 17, 2026; development build `110a197`. This capture predates the country labels in v0.1.2. [Screenshot provenance](docs/images/os9/README.md).*

## Explore

- **Turn and zoom:** drag the globe, recenter or navigate with the keyboard.
- **Read the landscape:** choose biome-colored **Map** or elevation-shaded **Relief**.
- **Discover places:** find a country or city by name, or select one on the globe, for its information card. Country names follow the globe as it turns.
- **Add context:** toggle borders, latitude/longitude lines and the day/night boundary.
- **Measure and orient:** find great-circle distances and bearings, with a compass, scale and metric or imperial units.

Built for older computers first, Poodle Earth has a portable C++20 core and native Classic Macintosh and Unix/X11 frontends. The Classic application uses the Macintosh Toolbox and QuickDraw directly.

## Download and run

The links in this section are for **v0.1.5 — One Disc, Many Systems**, released on December 15, 2026. The rest of this page describes the source it comes with, which may be newer. See the [changelog](CHANGELOG.md) and [all releases](https://github.com/jackwillis/poodle-earth/releases).

[**Download the multi-system CD image (.iso)**](https://github.com/jackwillis/poodle-earth/releases/download/v0.1.5/PoodleEarth-0.1.5-adc7b35-OneDisc-rebuilt.iso). Mount it or burn it as a CD image. The HFS view contains the Classic Mac application and ReadMe. Linux and NetBSD can install their packages from the ISO 9660 view. [Release notes](https://github.com/jackwillis/poodle-earth/releases/tag/v0.1.5) · [SHA-256 checksums](https://github.com/jackwillis/poodle-earth/releases/download/v0.1.5/SHA256SUMS).

| Platform | Standalone download | Installation |
| --- | --- | --- |
| **Classic Mac OS, PowerPC** | [StuffIt archive (.sit)](https://github.com/jackwillis/poodle-earth/releases/download/v0.1.5/PoodleEarth-0.1.5-adc7b35.sit) | Expand with StuffIt Expander. From the disc, copy the application and accompanying files to a writable folder with Finder. |
| **Linux x86-64, X11** | [Linux archive (.tar.gz)](https://github.com/jackwillis/poodle-earth/releases/download/v0.1.5/poodle-earth-0.1.5-adc7b35-linux-x86_64.tar.gz) | Requires glibc 2.34 or newer. Follow the included `INSTALL.txt`. |
| **NetBSD 11.1, X11** | [amd64 (.tgz)](https://github.com/jackwillis/poodle-earth/releases/download/v0.1.5/poodle-earth-0.1.5-NetBSD-11.1-amd64-linux-assembled.tgz) · [macppc (.tgz)](https://github.com/jackwillis/poodle-earth/releases/download/v0.1.5/poodle-earth-0.1.5-NetBSD-11.1-macppc-linux-assembled.tgz) | Install the package for your architecture with `pkg_add`. |

Classic Mac copies need to preserve resource forks and Finder information. The application has a **24 MB preferred / 12 MB minimum** memory setting and is PowerPC-only. Use the HFS root application and ReadMe for the Classic install. Finder also shows files for other systems, and some disc-wide files open incorrectly in Classic Mac editors. [User guide](docs/user-guide.md) · [Classic disc view limitation](https://github.com/jackwillis/poodle-earth/issues/384).

Matching source is available for [Classic Mac](https://github.com/jackwillis/poodle-earth/releases/download/v0.1.5/PoodleEarth-0.1.5-adc7b35-source.tar.gz) and for [Linux and NetBSD](https://github.com/jackwillis/poodle-earth/releases/download/v0.1.5/poodle-earth-0.1.5-adc7b35-source.tar.gz).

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
| **Line and branch coverage** | Measures exercised code in `src/core`, `src/data` and `src/render` using GCC/gcov. No percentage threshold. | [Annotated report and tested revision](https://jackwillis.github.io/poodle-earth/coverage/) |
| **Cross-builds and packaging** | Check target compilation and package construction, including Retro68. | [All workflows](https://github.com/jackwillis/poodle-earth/actions) |

The coverage badges describe the latest available successful **main** report, which may lag the current commit. Analysis and fuzzing are diagnostics, not additional release gates. Their introduction and initial run status are tracked in [#325](https://github.com/jackwillis/poodle-earth/issues/325); a missing result is not a pass. [Run the checks locally](docs/testing-and-analysis.md).

Host checks and cross-builds do not replace native acceptance on Classic Mac OS. The X11 acceptance test exercises application handling of a delivered `XSendEvent` key event; it does not test physical input, keyboard focus or server key routing. Test counts and coverage percentages are evidence about a particular build, not a guarantee of correctness.

## What is in the atlas?

The built-in atlas combines **[Natural Earth](https://www.naturalearthdata.com/)** coastlines and boundaries, **[NOAA NCEI ETOPO 2022](https://www.ncei.noaa.gov/products/etopo-global-relief-model)** elevation and bathymetry, **[Wikidata](https://www.wikidata.org/)** places, and adapted **[RESOLVE Ecoregions](https://ecoregions.world/)** biome classes.

The data are simplified for older computers: the current atlas contains **323 city points**, coarse terrain and generalized borders. Small islands, some countries and many cities are missing; there are no street maps. Boundaries are cartographic references, not statements about political status.

See the [complete credits and license notices](data/DATA-CREDITS.txt), [source provenance](data/SOURCES.md) and [data licensing policy](docs/licensing-policy.md). Geographic datasets retain their own licenses; Poodle Earth code is **GNU GPL, version 3 or later**.

## Where next?

- **v0.2 — The Atlas on the Map:** clearer labels, discovery and geographic navigation.
- **Later:** richer offline geography, regional editions and additional platforms where practical and tested.

The [roadmap](https://github.com/jackwillis/poodle-earth/issues/212), [milestones](https://github.com/jackwillis/poodle-earth/milestones) and [issues](https://github.com/jackwillis/poodle-earth/issues) track work in progress. Plans can change; unreleased features are not included in the published downloads.

Poodle Earth draws inspiration from classic Macintosh atlases, [NetBSD](https://www.netbsd.org/), [KDE Marble](https://marble.kde.org/), [NASA WorldWind](https://worldwind.arc.nasa.gov/) and [Kiwix](https://www.kiwix.org/). It is an independent project, learning from the work of many others.
