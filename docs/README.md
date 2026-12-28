# Documentation index

## For users

- [Poodle Earth overview and published download](../README.md)
- [Installation, controls and troubleshooting](user-guide.md) · [Classic ReadMe](../os9/ReadMe.txt)
- [CD image installation and exact test evidence](os9-cd-image.md)
- [Release disc manifests: what each hybrid release disc carries](release-discs/README.md)
- [Changelog](../CHANGELOG.md) · [v0.1.0 notes](release-notes-0.1.md) · [v0.1.1 notes](release-notes-0.1.1.md) · [v0.1.2 notes](release-notes-0.1.2.md) · [v0.1.3 notes](release-notes-0.1.3.md) · [v0.1.4 notes](release-notes-0.1.4.md) · [v0.1.5 notes](https://github.com/jackwillis/poodle-earth/releases/tag/v0.1.5) · [v0.1.6 notes](https://github.com/jackwillis/poodle-earth/releases/tag/v0.1.6)
- [Data credits](../data/DATA-CREDITS.txt)

## For contributors

- [Build, test and contribution entry point](../CONTRIBUTING.md)
- [Python tooling](python-tooling.md) · [atlas production](../atlas/README.md)
- [C++20 guidelines](cpp-guidelines.md) · [data and third-party licensing](licensing-policy.md) · [public-repository hygiene](public-repo-hygiene.md)
- [Website maintenance](website-maintenance.md) · [Codex notes](agents/codex.md)

## Architecture and verification

- [Architecture](architecture.md) · [backlog](backlog.md) · [toolchains](toolchain.md)
- [Product direction](design/product-direction-2026-11-10.md) · [entity/navigation contract](design/entity-navigation-contract.md) · [draft ADR 0005](adr/0005-entity-identity-and-navigation.md) · [workstation and scripting ideas](design/geographic-workstation-and-scripting.md)
- [Typography](design/typography.md) · [font inventory, 2026-11-28](design/font-inventory-2026-11-28.md) · [ADR 0007: font roles](adr/0007-font-roles.md)
- [Classic Mac acceptance](ux-acceptance.md) · [OS 9 proof](os9-proof.md)
- [Release checklist](release-checklist.md) · [packaging notes](release-packaging-notes.md)
- [Python tooling](python-tooling.md) · [atlas production](../atlas/README.md)
- [Data sources and attribution](../data/SOURCES.md)

## Subsystems and decisions

- [Pack formats](atlas-format.md) · [elevation](elevation-format.md) · [places](place-format.md) · [countries (GPOL)](country-format.md) · [land classes](landclasses-format.md) · [local elevation packs](elevation-import.md)
- [Terrain](terrain.md) · [refinement](refinement.md) · [refinement order](refinement-order.md) · [progressive resolution](progressive-resolution-plan.md) · [performance](perf/README.md)
- [OS 9 cooperative scheduling](os9-scheduling.md) · [G4 benchmark workflow](g4-benchmark.md) · [Classic trace replay](classic-trace-replay.md) · [edition size report](floppy-size.md) · [X11 tools](toolbar.md)
- [Fetch and pack installation design](fetch-design.md)
- [Rendering and portability experiment registry](research/rendering-experiment-program.md) (exploratory, nonbinding)
- [Camera interaction study: KDE Marble and Poodle Earth](research/marble-camera-245.md) (research for #245; unadopted, no implementation authorized)
- [Architecture decisions](adr/0001-m2-to-m5-decisions.md) · [rendering and usability (ADR 0002)](adr/0002-rendering-shared-code-and-usability.md) · [atlas builder boundary](adr/0003-atlas-production-boundary.md) · [map ocean skip (ADR 0004)](adr/0004-map-ocean-skip.md)
- [Typography](design/typography.md) · [text layout](design/text-layout.md) · [country labels](design/country-labels.md) · [English-first UI](design/english-first-ui.md) · [menu bar](design/menu-bar.md)
- [Application controller: who decides what](design/application-controller.md) · [application state: Find, Information and what stays native](design/application-state.md) (prototype) · [canvas front end experiment](research/canvas-frontend/README.md) (research, nonbinding)
- [Shared presentation](design/shared-presentation-architecture.md) · [rendering backends and execution](research/rendering-backends-and-execution.md) (exploratory, nonbinding)
- [CD-ROM atlas research](research/cd-rom-atlas-architecture.md) · [Classic Mac memory](research/classic-mac-memory.md)
- [Cross-platform frontends and distribution](research/cross-platform-frontends-and-distribution.md) (exploratory, nonbinding)
- [November 2026 platform RICE methodology, scenario and package-channel snapshots](research/platform-rice-2026-11.md) (hypothetical, not adoption forecasts)
- [Historical Java 1.4/1.1 runtime evidence and licensing research](research/historical-java-compatibility.md) · [proposed PE-JAVA scientific protocol](research/pe-java-experimental-protocol.md) (research only; no implementation authorized)
- [November 2026 CMake audit and post-audit record](research/repository-cmake-audit-2026-11.md) (dated observations, existing #126 ownership)
- [v0.2 repository modernization proposal](design/repository-modernization-v0.2.md) (planning only; no approved moves or release gate)

## Dated records (kept in place; may be superseded by code, ADRs and issues)

- [v2 design specification](v2-design.md) (proposed 2026-11-01) · [prototype notes](prototype-notes.md)
- [UI audit, 2026-11-09](ui-audit-2026-11-09.md) · [Classic Mac readiness audit, 2026-11-10](os9-readiness-audit-2026-11-10.md)

## Historical work records

[Archived handoff](history/handoff.md), [restart notes](history/agent-restart-2026-11-08.md), [project notes](history/project-notes.md), [overnight record](history/overnight-progress.md), [M1 plan](history/m1-plan.md), [CI issue #7 record](history/ci-issue-7.md) and [history](history/) can be stale. Current code/issues and release acceptance override old agent notes. Keep private machine operations outside public docs.

[AGENTS.md](../AGENTS.md) defines the current agent operating contract.
