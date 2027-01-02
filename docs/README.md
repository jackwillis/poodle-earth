# Documentation index

This page says where things are written down. It does not track status: issues, labels and milestones
do, and [AGENTS.md](../AGENTS.md) says how to read them.

## Start here, by task

Read [AGENTS.md](../AGENTS.md) first. Then read the row from left to right and stop when you have
enough. In an issue, read the description and then the newest comments; a later owner decision
replaces an earlier one. Open pull requests that name the issue show work already under way.

| Task | Read | Then the live owner | Needs Jack |
| --- | --- | --- | --- |
| Build another native front end | [Architecture](architecture.md), [ADR 0002](adr/0002-rendering-shared-code-and-usability.md) D6 (what is shared), [X11 resize contract](x11-resize.md) | [#256](https://github.com/jackwillis/poodle-earth/issues/256) (shared controller), [#114](https://github.com/jackwillis/poodle-earth/issues/114) (shared state), [#404](https://github.com/jackwillis/poodle-earth/issues/404) (workspace), then the toolkit: [#183](https://github.com/jackwillis/poodle-earth/issues/183) FLTK, [#178](https://github.com/jackwillis/poodle-earth/issues/178) browser, [#253](https://github.com/jackwillis/poodle-earth/issues/253) Tiger | Starting a port; any support claim |
| Improve which cities are shown | [Country and city labels](design/country-labels.md), [place format](place-format.md) (population tiers) | [#38](https://github.com/jackwillis/poodle-earth/issues/38), with its [experiment design](https://github.com/jackwillis/poodle-earth/issues/38#issuecomment-8080771956); [#88](https://github.com/jackwillis/poodle-earth/issues/88) symbols; [#153](https://github.com/jackwillis/poodle-earth/issues/153) which cities are in the pack | Choosing the rule from a visual comparison |
| Implement Back and Forward | [Navigation contract](design/entity-navigation-contract.md), [Find's interim behaviour](design/find-index.md), [draft ADR 0005](adr/0005-entity-identity-and-navigation.md) | [#378](https://github.com/jackwillis/poodle-earth/issues/378), starting at the [decisions of 2026-12-25](https://github.com/jackwillis/poodle-earth/issues/378#issuecomment-8076474753) | The history rules; accepting ADR 0005 |
| Investigate a Classic drawing defect | [Compositing order](architecture.md#compositing-order), [OS 9 scheduling](os9-scheduling.md), [trace replay](classic-trace-replay.md) | [#267](https://github.com/jackwillis/poodle-earth/issues/267) (repaint while held), [#381](https://github.com/jackwillis/poodle-earth/issues/381) (replay), [#256](https://github.com/jackwillis/poodle-earth/issues/256) | Every run on the G4. An emulator run is not Mac OS evidence |
| Change what a reader sees, presses or reads | [Accessibility and interaction reference](design/accessibility.md), [reader journeys](design/reader-journeys.md) | [#404](https://github.com/jackwillis/poodle-earth/issues/404) (workspace) | New interaction rules; changing a platform's conventions |
| Prepare a release | [Release checklist](release-checklist.md), [disc manifests](release-discs/README.md), [packaging notes](release-packaging-notes.md) | The integration issue in the milestone whose description starts `Status: current` | Scope, merges, tag, publication, hardware runs |
| Add geographic data | [Licensing policy](licensing-policy.md), [data sources](../data/SOURCES.md), [atlas production](../atlas/README.md), [ADR 0003](adr/0003-atlas-production-boundary.md) | [#52](https://github.com/jackwillis/poodle-earth/issues/52); [#379](https://github.com/jackwillis/poodle-earth/issues/379) for states and provinces; [#137](https://github.com/jackwillis/poodle-earth/issues/137) for facts on cards | Every new source or licence |
| Continue the application controller | [Architecture](architecture.md), [ADR 0002](adr/0002-rendering-shared-code-and-usability.md) D6 | The [direction on #114](https://github.com/jackwillis/poodle-earth/issues/114#issuecomment-8073138322), then the [integration checklist on #256](https://github.com/jackwillis/poodle-earth/issues/256#issuecomment-8069608061) and later comments | Merge order; changes to Classic |

## Owner decisions recorded only in issues

These govern current work. When this table was written, no ADR or design document on `main` held them. Check the issue for
anything newer. Agent comments record them; the decisions are Jack's.

| Date | Decision | Where |
| --- | --- | --- |
| 2026-12-25 | Application state that means something to the reader moves into `Model` step by step. Widgets, focus, fonts and drawing stay native. | [#114](https://github.com/jackwillis/poodle-earth/issues/114#issuecomment-8073138322) |
| 2026-12-25 | Night, measuring and name settings move into `Model`. Reporting work through `Effects` fits ADR 0002 D6. | [#256](https://github.com/jackwillis/poodle-earth/issues/256#issuecomment-8069608061) |
| 2026-12-25 | Back: history for the session only, Reset View makes no entry, and the keys are chosen. | [#378](https://github.com/jackwillis/poodle-earth/issues/378#issuecomment-8076474753) |
| 2026-12-19, 2026-12-25 | One main window with an Information sidebar that can be hidden. This replaced the multi-window plan in [#148](https://github.com/jackwillis/poodle-earth/issues/148). Map looks belong in the sidebar. | [#404](https://github.com/jackwillis/poodle-earth/issues/404), [sidebar contents](https://github.com/jackwillis/poodle-earth/issues/404#issuecomment-8076474472) |
| 2026-12-19 | FLTK is the preferred direction to evaluate for the Unix reader. Xlib stays the working reference, and no migration is authorized. | [#183](https://github.com/jackwillis/poodle-earth/issues/183) |
| 2026-12-15 | Country names will be in capitals. A comparison by eye comes before the change. | [#38](https://github.com/jackwillis/poodle-earth/issues/38#issuecomment-7760271681) |
| 2026-12-14 | One cartographic style for moving and settled maps. | [#25](https://github.com/jackwillis/poodle-earth/issues/25#issuecomment-7717824246) |
| 2026-11-20 | Collect acceptance evidence with instruments where they can be trusted, not from memory. | [#254](https://github.com/jackwillis/poodle-earth/issues/254) |

## For users

- [Poodle Earth overview and published download](../README.md)
- [Installation, controls and troubleshooting](user-guide.md) · [Classic ReadMe](../os9/ReadMe.txt)
- [CD image installation and exact test evidence](os9-cd-image.md) · [running in an emulator](install-emulators.md)
- [Release disc manifests: what each hybrid release disc carries](release-discs/README.md)
- [Changelog](../CHANGELOG.md) · [v0.1.0 notes](release-notes-0.1.md) · [v0.1.1 notes](release-notes-0.1.1.md) · [v0.1.2 notes](release-notes-0.1.2.md) · [v0.1.3 notes](release-notes-0.1.3.md) · [v0.1.4 notes](release-notes-0.1.4.md) · [v0.1.5 notes](https://github.com/jackwillis/poodle-earth/releases/tag/v0.1.5) · [v0.1.6 notes](https://github.com/jackwillis/poodle-earth/releases/tag/v0.1.6)
- [Data credits](../data/DATA-CREDITS.txt)

## For contributors

- [Build, test and contribution entry point](../CONTRIBUTING.md)
- [Python tooling](python-tooling.md) · [atlas production](../atlas/README.md)
- [C++20 guidelines](cpp-guidelines.md) · [testing and code analysis](testing-and-analysis.md) · [data and third-party licensing](licensing-policy.md) · [public-repository hygiene](public-repo-hygiene.md)
- [Website maintenance](website-maintenance.md) · [Codex notes](agents/codex.md)

## Architecture and verification

- [Architecture](architecture.md) · [backlog](backlog.md) · [toolchains](toolchain.md)
- [Product direction](design/product-direction-2026-11-10.md) · [entity/navigation contract](design/entity-navigation-contract.md) · [Find and Index](design/find-index.md) · [draft ADR 0005](adr/0005-entity-identity-and-navigation.md) · [workstation and scripting ideas](design/geographic-workstation-and-scripting.md)
- [Accessibility and interaction reference](design/accessibility.md) · [reader journeys](design/reader-journeys.md)
- [Font inventory, 2026-11-28](design/font-inventory-2026-11-28.md) · [ADR 0007: font roles](adr/0007-font-roles.md)
- [Classic Mac acceptance](ux-acceptance.md) · [OS 9 proof](os9-proof.md) · [X11 acceptance test](x11-acceptance.md) · [X11 resize contract](x11-resize.md)
- [Release checklist](release-checklist.md) · [packaging notes](release-packaging-notes.md) · package notes for [Linux](../packaging/linux-x86_64/ACCEPTANCE.md), [NetBSD/amd64](../packaging/netbsd-amd64/README.md) and [NetBSD/macppc](../packaging/netbsd-macppc/PROVENANCE.md)
- [Data sources and attribution](../data/SOURCES.md)

## Subsystems and decisions

- [Pack formats](atlas-format.md) · [elevation](elevation-format.md) · [places](place-format.md) · [countries (GPOL)](country-format.md) · [land classes](landclasses-format.md) · [local elevation packs](elevation-import.md)
- [Terrain](terrain.md) · [refinement](refinement.md) · [refinement order](refinement-order.md) · [progressive resolution](progressive-resolution-plan.md) · [performance](perf/README.md)
- [OS 9 cooperative scheduling](os9-scheduling.md) · [G4 benchmark workflow](g4-benchmark.md) · [Classic trace replay](classic-trace-replay.md) · [edition size report](floppy-size.md) · [X11 tools](toolbar.md)
- [Fetch and pack installation design](fetch-design.md)
- [Country-aware city selection research](../atlas/reports/country-selection-research.md)
- [Names and features for editorial review, 2027-01-02](../atlas/reports/editorial-review-2027-01-02.md): country names, capitals, lake shores, rivers, seas (nothing approved)
- [Research index](research/README.md): finished research kept on closed pull requests, and questions with an experiment already designed
- [Rendering and portability experiment registry](research/rendering-experiment-program.md) (exploratory, nonbinding)
- [Camera interaction study: KDE Marble and Poodle Earth](research/marble-camera-245.md) (research for #245; unadopted, no implementation authorized)
- [Architecture decisions](adr/0001-m2-to-m5-decisions.md) · [rendering and usability (ADR 0002)](adr/0002-rendering-shared-code-and-usability.md) · [atlas builder boundary](adr/0003-atlas-production-boundary.md) · [map ocean skip (ADR 0004)](adr/0004-map-ocean-skip.md)
- [Typography](design/typography.md) · [text layout](design/text-layout.md) · [country labels](design/country-labels.md) · [English-first UI](design/english-first-ui.md) · [menu bar](design/menu-bar.md)
- [Application controller: who decides what](design/application-controller.md) · [application state: Find, Information and what stays native](design/application-state.md) (prototype) · [canvas front end experiment](research/canvas-frontend/README.md) (research, nonbinding)
- [Shared presentation](design/shared-presentation-architecture.md) · [rendering backends and execution](research/rendering-backends-and-execution.md) (exploratory, nonbinding)
- [Electronic atlas history and geographic hypermedia](research/electronic-atlas-history-2026-12-31.md) (research, nonbinding) · [annotated research references](research/references.md)
- [CD-ROM atlas research](research/cd-rom-atlas-architecture.md) · [evidence for progressive detail](research/progressive-detail-evidence.md) · [Classic Mac memory](research/classic-mac-memory.md)
- [What each change invalidates, and what is redone](research/visual-currency.md) (audit)
- [Cross-platform frontends and distribution](research/cross-platform-frontends-and-distribution.md) (exploratory, nonbinding)
- [November 2026 platform RICE methodology, scenario and package-channel snapshots](research/platform-rice-2026-11.md) (hypothetical, not adoption forecasts)
- [Historical Java 1.4/1.1 runtime evidence and licensing research](research/historical-java-compatibility.md) · [proposed PE-JAVA scientific protocol](research/pe-java-experimental-protocol.md) (research only; no implementation authorized)
- [November 2026 CMake audit and post-audit record](research/repository-cmake-audit-2026-11.md) (dated observations, existing #126 ownership)
- [v0.2 repository modernization proposal](design/repository-modernization-v0.2.md) (planning only; no approved moves or release gate)

## Dated records (kept in place; may be superseded by code, ADRs and issues)

- [v2 design specification](v2-design.md) (proposed 2026-11-01) · [prototype notes](prototype-notes.md)
- [Accessibility audit, 2026-12-28](accessibility-audit-2026-12-28.md) · [UI audit, 2026-11-09](ui-audit-2026-11-09.md) · [Classic Mac readiness audit, 2026-11-10](os9-readiness-audit-2026-11-10.md)

## Historical work records

[Archived handoff](history/handoff.md), [restart notes](history/agent-restart-2026-11-08.md), [project notes](history/project-notes.md), [overnight record](history/overnight-progress.md), [M1 plan](history/m1-plan.md), [CI issue #7 record](history/ci-issue-7.md) and [history](history/) can be stale. Current code/issues and release acceptance override old agent notes. Keep private machine operations outside public docs.

[AGENTS.md](../AGENTS.md) defines the current agent operating contract.
