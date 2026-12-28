# Poodle Earth roadmap

This page holds planning policy and the theme of each large milestone. It holds no status.
[GitHub milestones](https://github.com/jackwillis/poodle-earth/milestones) say what each release
contains and which one is current; [issues](https://github.com/jackwillis/poodle-earth/issues) say
what is ready, active or blocked. The [product brief](design/product-direction-2026-11-10.md) gives
product direction, and the [documentation index](README.md) links everything else.

The longer page this replaced, with its release narratives and dated work orders, is
[archived](history/backlog-through-2026-12-25.md).

## Planning policy

- **Keep Elm-style `Model / Msg / update / Effects`.** Application decisions remain deterministic; small Model state changes in `update()`. Published geographic input and per-job view plans are logically immutable, while framebuffers and rendering workspaces remain mutable.
- **Offline-first, no maintainer-operated services.** A bundled atlas remains fully usable without downloads. Optional fetching awaits vetted hosts, provenance, resource safety and consent.
- **v0.1 does not wait for speculative architecture work.** Hardware acceptance, complete CI verification, requirements, attribution and release packaging (StuffIt archive, MacBinary, disk image) are release priorities.
- **Adaptive by default:** Globe adapts to the computer, rather than requiring the user to configure the computer for Globe. Memory and geographic detail are managed automatically; advanced resource controls and developer diagnostics remain optional.
- **Progressive computation is a core technique; presentation is a UX hypothesis.** Compare current expressive reveal, minimal-delay and adaptive variants with representative users and on the real G4. Do not impose theatrical delays or weaken accessibility.
- **Evidence before optimization:** match view/style/hardware; measure input responsiveness, worst continuation, first useful frame, total completion, copy/upload cost and pixel correctness.
- **Safety:** honor [agent contract](../AGENTS.md) for protected machines, worktrees and release authorization. The tracker authorizes planning, not unattended device access or publication.

### Classifying and slicing work

These are **dimensions of the same issue**, not three new trackers. Existing area/priority/status labels remain useful filters; the optional GitHub Project is a view, not authority. A workstream is also a *view* over existing issues, not automatically a new epic or label.

**Work classification at each decision point:**

| Class | Rule | Scheduling |
| --- | --- | --- |
| **Release commitment** | Required for a specific owner-approved customer-facing release outcome or explicit acceptance gate | Assign one agreed release milestone and verify the stated artifact/target; owner controls scope and readiness |
| **Opportunistic horizontal slice** | A bounded, independently useful correctness/portability/performance increment with its own test, even if it assists later milestones | May land in a patch without becoming a blocker; link to capability owner and actual release notes, not a speculative future milestone |
| **Independent research** | One falsifiable question with baseline, alternative, control/negative result, budget/stop rule and a decision it enables | Usually unmilestoned; research success is not authorization to refactor, claim platform support, or impose a release gate |

**Use small slices, not epic-sized implementation tickets.** An **XS** change is one localized fix or correction; **S** (preferred) is one observable, testable outcome with fallback; **M** needs splitting if its acceptance, ownership or integration diverges; **L** is a capability/epic view, never one all-or-nothing release gate. **Research** has a question, test, bounded evidence and decision instead of a shipped feature. These are review/integration sizes, **not coding-hour estimates**; artificial issue fragmentation has a cost. A horizontal slice proves one shared guarantee with at least one real consumer; a vertical slice proves an end-to-end behavior on a specified target. Prefer the smallest combination that actually exercises the contract.

**Promotion requires an explicit decision and typed evidence:** idea or research question → characterized experiment → separately scoped implementation → host/CI regression → named native target behavior → exact-package/offline acceptance → owner-approved public support/release. Not every task needs every stage; no stage silently implies the next. In particular, compile ≠ link ≠ emulated launch ≠ native interaction ≠ installed package ≠ supported platform. Record revision, environment, artifacts, hashes or measured observations, failures and limitations at the point of observation. The portable cooperative implementation remains the fallback unless a reviewed alternative establishes its value.

Keep a soft limit of **one owner/hardware-intensive platform qualification at once**, without limiting harmless parallel agent research.

## Milestone themes

Four themes were set on 2026-11-10 (owner decision), without due dates. Patch releases between them
have their own milestones.

| Milestone | Outcome | Practical gate |
| --- | --- | --- |
| **v0.1 — The Classic Atlas** | The application as built on `main`: single window with sidebar, menus, palette, About and Preferences | [Hardware acceptance: v0.1](https://github.com/jackwillis/poodle-earth/issues/95), CI, verified minimum memory (#10), essential Mac polish (#11), fork-preserving release (#47, #12) |
| **v0.2 — The Atlas on the Map** | Text, labels, pointer readout, scale bar and compass, city symbols, help overlay, render performance measured (targeted improvements are v0.2.1) | Placement function and label rules (#36, #38), measured cost on the G4 (the measurements listed in #377, compared with the previous release), hardware acceptance for the release |
| **v0.3 — Memory and Packs** | Memory ledger and budget, low-memory handling, stable resource handles, versioned packs, external packs on Classic Mac OS, Preferences handling | Memory regression gate, tested degradation ladder, safe pack lifecycle (#55, #56, #58, #26, #31, #48, #49) |
| **v0.4 — The Expandable Atlas** | Richer optional data and editions | Full-edition data and volume layout (#50, #51), a third look (#75), optional acquisition (#28), CD-ROM research (#72) |

The owner-approved v0.3 outcome, bounded-memory external packs, is described in the November 22
section of closed draft [#252](https://github.com/jackwillis/poodle-earth/pull/252). Its split between
essential and optional work has not been matched to the milestone's issues.

### Incremental releases and milestone graduation (owner decision, 2026-11-13)

**Ship useful slices frequently; graduate milestones deliberately.** While Poodle Earth is pre-1.0, `0.1.x` releases may include compatible new features as well as fixes, documentation and polish. Each patch must be independently usable, versioned and packaged, with applicable CI, native-hardware acceptance, documentation, attribution and explicit owner publication approval. This is the project's documented pre-1.0 convention, **not a claim of strict post-1.0 Semantic Versioning patch semantics**.

A **minor release** (`0.2.0`, `0.3.0`) means that its broader product milestone's *agreed* acceptance criteria work together and have been verified, not that a large number of new features must first land in that release. Completing or deferring scope is an owner decision with an issue record; merely exhausting a planned patch sequence does not authorize a minor release. Keep hardware acceptance and release scope explicit for **every published version**, including patches.

After v0.2.0, **v0.2.x** patches can incrementally build toward **v0.3.0 — Memory and Packs** under the same policy; do not promise the number or content of those future patches.

**Platform feature-parity policy (owner decision, 2026-11-13).** Feature development and *published guarantees* have different cadences:

- **Patch releases** (`x.y.z` with `z > 0`) may ship new functionality on just one supported frontend, with the other frontend(s) catching up later. Release notes and feature issues must name exactly which frontends support the feature and which do not. This is intentional, documented parity debt, not an implicit promise of a matching UI in that patch.
- **Minor and major releases** (`x.y.0`, including `x.0.0`) are **functional-parity checkpoints** for the **owner-approved core feature set** across the frontends supported by that release (currently Classic Mac OS and X11). Equivalent user outcomes are required, **not pixel-identical widgets or identical native interaction conventions**. Only explicit owner-approved platform-specific exceptions, recorded with rationale in the release issue and notes, may remain.
- **At every release**, portable core/build compatibility, regression avoidance, safety, data integrity and the already-required testing/acceptance for artifacts actually shipped remain mandatory. An OS 9-first feature must not break the X11 build or existing behavior; cross-compilation alone is not native acceptance.
- **Track parity debt as features land:** each platform-specific issue/PR identifies frontend coverage, missing equivalents and a linked catch-up task or acceptance item. Plan and integrate catch-up throughout the cycle when practical; verify and close or expressly waive the remaining debt at the minor/major graduation gate. See [#114](https://github.com/jackwillis/poodle-earth/issues/114) for exploratory shared-presentation research; parity does not require adopting a shared UI abstraction.
- This policy applies **prospectively**; it does not reinterpret historical v0.1.0 claims, change supported-platform declarations, automatically move issues/milestones, or authorize release-scope changes, hardware access or publication.

> **Later direction, 2026-11-18:** Jack described parity as shared meaning: correct geography, stable
> identities, the same actions and the same application state. Windows, controls, tools and appearance
> may differ ([#114](https://github.com/jackwillis/poodle-earth/issues/114#issuecomment-6994745328)).
> Whether the minor-release checkpoint above should change is
> [still an open question](https://github.com/jackwillis/poodle-earth/issues/114#issuecomment-7146175630).
> Until Jack decides, it stands as written.

**GitHub tracking:** An issue can have only one milestone. Assign concrete deliverables to the *specific approved release milestone* when ready; use the cross-release epic ([#35](https://github.com/jackwillis/poodle-earth/issues/35) for v0.2 usability), issue links and the thematic milestone's remaining integration/acceptance work to track the full outcome. Avoid double-counting issues or insisting that every exploratory idea must ship before graduation. The release roadmap is explanatory; GitHub issues, labels and milestones are the live state. **This policy does not assign work, set `status: ready`, move issues, change release scope, create release tags or authorize hardware access.**

**Hardware acceptance per release (owner decision, 2026-11-10).** Each release gets one "Hardware acceptance: vX.Y" issue with a fixed checklist, a run record (hardware, OS, build, StuffIt Expander version) and evidence per item. #8 was closed and its open items carried into the v0.1 issue. #9 and #10 stay as measurement issues that feed it. Proposal, not adopted: use the Classic Mac `vers` resource stages (for example 0.2b1) to label candidate builds, and run the acceptance issue against each candidate.

No due dates or fixed feature commitments have been set.

### Editions and distribution (owner decision, 2026-11-07)

- **The 1.44 MB floppy edition is paused.** It stays buildable and its build target stays in CI, but it is no longer a release target and size squeezing stops. Its first bare OS 9 run (2026-11-07) remains the performance baseline.
- **Distribution is digital first:** a StuffIt archive as the headline download, with the MacBinary file and a raw HFS disk image as fallbacks ([#47](https://github.com/jackwillis/poodle-earth/issues/47), [#12](https://github.com/jackwillis/poodle-earth/issues/12)). Physical media (CD-R, floppy) come later and are optional.
- **A larger edition ships as an application plus a data folder**, laid out like a CD and published as a disk image first: external data packs on Classic Mac OS ([#48](https://github.com/jackwillis/poodle-earth/issues/48)), running from a read-only volume ([#49](https://github.com/jackwillis/poodle-earth/issues/49)), the full-edition data ([#50](https://github.com/jackwillis/poodle-earth/issues/50)) and the volume layout ([#51](https://github.com/jackwillis/poodle-earth/issues/51)).

### Layered atlas (2026-11-09)

**Agreed product direction:** an immediately usable Earth bundled into the executable, with optional external finer world/regional data. The same renderer and automatic managed-RAM policy work with standalone, copied-to-disk, read-only image or eventual CD distributions. There is **no Full/Compact startup chooser**. The embedded atlas is the reliable fallback; optional resources are validated, loaded/evicted safely, and must not block active navigation.

## Adaptive memory and developer diagnostics (owner decision, 2026-11-08)

The proposed **Full/Compact atlas selection screen at startup is superseded**. Globe launches directly into the embedded, offline-capable atlas; geographic resource loading, retention and eviction adapt to the actual available budget. Disk-distributed atlas editions and optional packs remain distinct from automatic *runtime* memory management.

- **Minimal memory UX:** [#56](https://github.com/jackwillis/poodle-earth/issues/56) owns Automatic as the default and a single optional Advanced preference for a maximum *managed atlas memory* budget (not total app memory or the Classic Mac Finder partition). [#57](https://github.com/jackwillis/poodle-earth/issues/57) owns quality-preserving cache eviction and safe fallbacks. Routine low-memory behavior is silent; only visibly unavailable detail merits a restrained, nonmodal notice.
- **Detailed logs:** [#62](https://github.com/jackwillis/poodle-earth/issues/62) adds a separate optional activity log window on Classic Mac OS and X11, informed by WhatItBeLike's existing diagnostics. [#59](https://github.com/jackwillis/poodle-earth/issues/59) remains the owner of underlying metrics and measurement semantics.
- **Developer console:** [#63](https://github.com/jackwillis/poodle-earth/issues/63) explores an optional Forth REPL for observation and controlled navigation/debugging commands. It is developer tooling, not a prerequisite for the log window, normal atlas operation or a general third-party scripting API.

Keep these as separate tracked changes rather than expanding the memory-management epic to own the console and log UI. No new v0.1 release gate or unapproved runtime implementation is implied.

## Atlas production as a parallel project (2026-11-07)

The owner approved treating Globe as **two cooperating projects in one repository**: the portable interactive runtime and a reproducible, transparent atlas-production pipeline whose source selection, editorial rules, geographic QA and edition recipes can evolve separately. The interface is versioned, strictly bounded atlas packs; no new runtime GIS dependency or infrastructure is implied. See [ADR 0003](adr/0003-atlas-production-boundary.md).

## Planning vocabulary

- **Area labels** (such as `area: data` or `area: architecture`) identify a durable field of responsibility; they are not deliverables.
- **Epics** collect substantial multi-issue capabilities with a recognizable completion condition. Some existing historical `epic` issues also serve as long-lived coordination umbrellas; **do not automatically reorganize, relabel or close them** to enforce a taxonomy.
- **Vertical slices** are the smallest useful, testable outcomes for a person using or developing the product. They may cross data preparation, portable model, native presentation and acceptance; they need not each be a new epic or a standalone issue.
- **Milestones** describe what an approved release delivers and what must be accepted for publication. They are neither workstream tags nor epic-completion counters. An issue has one milestone; cross-release work can be linked through existing epics and issues. Only the owner may approve scope or readiness changes.

Avoid an evergreen catch-all Future milestone.

## Epics

An epic groups related issues across releases and has no milestone. Each one lists its own work.

| Epic | Outcome | Active issue |
| --- | --- | --- |
| Classic Macintosh experience | Hardware-native, responsive and accessible Classic UI | [#1](https://github.com/jackwillis/poodle-earth/issues/1) |
| Responsive progressive rendering | Interruptibility, perceptual performance and purposeful presentation | [#2](https://github.com/jackwillis/poodle-earth/issues/2) |
| Portable application architecture | Evolve Elm-style state, immutable data, mutable workspaces | [#3](https://github.com/jackwillis/poodle-earth/issues/3) |
| Geographic discovery and visual design | Useful offline geography, search, layers and visual clarity | [#4](https://github.com/jackwillis/poodle-earth/issues/4) |
| Offline data and acquisition | Validated packs, safe cache and optional provider ingestion | [#5](https://github.com/jackwillis/poodle-earth/issues/5) |
| Memory budgets and runtime resource management | One memory ledger and budget, a tested degradation ladder, honest metrics, Classic Mac Memory Manager handling | [#54](https://github.com/jackwillis/poodle-earth/issues/54) |
| Atlas production and geographic integrity | Reproducible data pipeline, editorial rules, identity, semantic QA and edition recipes | [#52](https://github.com/jackwillis/poodle-earth/issues/52) |
| Release engineering and verification | Reproducible CI and builds, target evidence | [#6](https://github.com/jackwillis/poodle-earth/issues/6) |

## Uncommitted future concepts (do not silently turn into implementation work)

Ruby scripting, fantasy cartography and a separate flat-map editor; native 68k support; arbitrary provider plugins; Perlin decoration; full immutability, universal coroutines, threading and a general-purpose compositor. Research issues should be created only when an objective, owner, scope and testable outcome emerge.
