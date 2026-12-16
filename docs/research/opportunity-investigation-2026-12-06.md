# Opportunity investigation, 2026-12-06

Research record · 2026-12-06 · Claude (Claude Code) · read-only study of `main` at `d9f838f`; no source, data, issue or milestone change

> **Status: research record, unadopted.** Nothing here sets `status: ready`, changes release scope, edits an Accepted ADR, or authorizes implementation. Every recommendation below is a proposal that needs the owner's decision. All measurements are host-only (Fedora Linux x86-64). None is hardware evidence.

## 1. Question and method

The question was: which code, feature or process improvements are worth the owner's attention next, judged on evidence rather than enthusiasm?

The method had four steps:

1. **Briefing.** A factual briefing drawn from AGENTS.md, the ADRs, `docs/backlog.md`, the product brief, milestones and open work. It separated facts from assumptions and listed no candidate ideas.
2. **Independent ideation.** Five separate investigation lines, each with a different brief: atlas exploration, retro performance, simplification, release and collaboration, and a contrarian product view. Each could return at most three hunches with evidence, a mechanism, the strongest counter-argument and the cheapest test. They returned 12 hunches in total.
3. **Synthesis.** Duplicates were merged and ideas already tracked were checked against issues. A first RICE estimate was made (Reach × Impact × Confidence ÷ Effort). Three finalists were chosen for investigation value, not for the largest score.
4. **Challenge.** Each finalist got two fresh reviewers who had not proposed it. One examined the causal claim and ran the smallest useful experiment. The other was adversarial and looked for contracts, dependencies, owner decisions and simpler alternatives. Both received the same neutral statement, without scores or each other's verdicts.

**Limits of the method.**
- All lines ran on the same model, with no control over sampling temperature. Agreement between reviewers is therefore not independent confirmation; it can share blind spots. Where reviewers agreed, the coordinator re-checked the decisive facts directly (§6).
- No usage telemetry exists. Every claim about user benefit is an assumption unless it is marked otherwise.

## 2. All hunches and their disposition

| Hunch | Origin line | Disposition |
|---|---|---|
| City list defects (missing Paris, Washington, Delhi...; "East Berlin"; duplicate Tokyo) | contrarian | **Finalist F1** |
| "Borders:" card line derived from shared GPOL edges | atlas | **Finalist F2** |
| Retire the 1.2 MB floppy payload limit as a Classic release gate; remove "floppy" naming | simplifier | **Finalist F3** |
| City labels do not avoid other cities' dots | atlas | Not a finalist. A spec-to-code gap (#38 says labels avoid dots, #217); see §7 |
| Name "Go to" box over the 481 embedded names | atlas | Excluded: #24 was deferred to v0.4 by the owner |
| Announce the project and add a feedback channel | contrarian | Not a finalist. An owner decision that no experiment can settle; see §7 |
| Measure NetBSD/macppc X11 present cost; MIT-SHM if it dominates | performance | Not a finalist. Needs an owner hardware session |
| Add moving-frame timing to the Classic timing build | performance | Not a finalist. Needs an owner hardware session; see §7 |
| Prune orphan bench executables and the GL-29 point codec | simplifier | Excluded: zero commits since 2026-11-11, so near-zero carrying cost; #31 may revive the codec |
| Read-only per-commit candidate status tool for releases | release | Excluded at this stage: low reach (release sessions only) |
| Report-only tracker drift lint | release | Excluded: already idea #166; the new evidence is listed in §7 |
| Separate GitHub identity for agents | release | Not a finalist. An owner decision on automation and access (AGENTS.md §2) |

## 3. Initial RICE (before challenge)

Units:
- Reach: the share of people who run the app (product rows) or of owner and agent sessions (process rows) touched within about three months, 0 to 1.
- Impact: 0.25 / 0.5 / 1 / 2 / 3.
- Confidence: 0 to 1.
- Effort: agent-days of implementation and review. Owner time is noted separately.

| Finalist | R | I | C | E | RICE | Input basis |
|---|---|---|---|---|---|---|
| F1 city list | 1.0 | 1 | 0.6 | 1–2 | 0.3–0.6 | defect measured; fix route assumed |
| F2 borders line | 0.6 | 0.5–1 | 0.5 | 1–3 | 0.05–0.3 | adjacency measured; benefit assumed |
| F3 floppy gate | 1.0 | 0.5 | 0.5 | 0.5–1 | 0.25–0.5 | headroom measured; risk assumed |

## 4. Finalist evidence

### F1. City list corrections ahead of the place-identity work

**Cause (measured).**
- The builder rebuilds the shipped pack byte for byte. The SHA-256 prefix is `2cd7ce082879` and the pack has 304 cities (`city_tiers.py`).
- The builder rules remove almost nothing:
  - The 1,000,000 population floor removes no rows, because the query already applies it.
  - The 30-per-country cap removes 230 rows: 222 in China, including Hong Kong, and 8 in India.
- The defects come from the query. `tools/places-builder/cities-large.sparql` keeps only items whose direct P31 is city (Q515) or big city (Q1549591). Items classed only as capital, metropolis or megacity are never returned.
- Paris, Delhi, Jakarta, Dhaka, Tehran, Kinshasa, Buenos Aires, Vienna, Osaka and the main Berlin and Madrid items are absent from the pinned 534-row snapshot. Paris was checked directly. The others come from a name scan by two reviewers.
- Washington, D.C. falls below the 1M rule.
- `atlas/reports/recommendation.md` §"Place selection and naming" already records this filter, and records that the current rule misses 119 of the 200 Natural Earth national-capital records.

**Census of the 304 shipped cities (measured).**
- About 22 cities above 1M that a reader would expect are missing.
- Two duplicate pairs: Tokyo (Q1490 at tier 0 and Q7473516 at tier 1) and Cali (Q51103 and Q23696223). *Corrected later on 2026-12-06:* the pairs are about 7.5 km (Tokyo) and 0.4 km (Cali) apart, and each second item is a separate Wikidata item nested inside the first (P131), not the same item; see #334.
- One historical entity: "East Berlin" (Q56037, country Q16957, the German Democratic Republic).
- Odd source labels: "Madrid city" (Q116170766), "Shobra Elkhema" and others.

**A more visible defect found during challenge (measured).**
- Tier 0 is a population of 10,000,000 or more (`TIER_FLOORS`, `build_places.py:20`). The query takes `MAX(P1082)` across mixed population definitions.
- 17 of the 27 tier-0 cities are in China. Baoding (11.5M, a prefecture figure), Shijiazhuang and Dongguan are among them.
- New York City (8.8M), London (8.8M), Cairo (9.8M), Mexico City (9.2M) and Seoul (9.7M) are all tier 1.
- The reviewer read in `tests/test_x11_hover_name.cpp:146` that the initial camera shows only tier 0. Coordinator verification stopped at the test assertion and does not cover a screenshot. *Corrected later on 2026-12-06:* a screenshot shows the home view (20°N 0°E) names only São Paulo, Moscow and Istanbul; the Chinese tier-0 cities are on the far side. The tier distribution appears when the globe is turned or zoomed, not in the initial view; see [the #153 proposal](city-tiers-interim-153.md) §1.
- This population rule belongs to #153 (P1, v0.4, "Calibrate population rules").

**Owner constraints (read).** #91, #151, #152, #153 and #53 each carry a scope guard: no production pack change and no silent source-QID fixups until a separately authorized slice. A change to the pack therefore needs an explicit owner decision, even for exclusions.

**Experiment (measured).** Adding Q7473516 and Q23696223 to `EXCLUDED` gives:
- 302 cities;
- tiers `[27, 42, 43, 190]`;
- 9,584 bytes, SHA-256 prefix `a0e3f0c337e3`.

No other city enters the selection, because neither country is at its cap.

**Reviewer disagreement and its resolution.**
- The causal reviewer proposed three parts: an exclude list, a rename list, and an include list of about 20 QIDs.
- The adversarial reviewer rejected the renames. The evidence supports the adversarial reviewer: "East Berlin" is Q56037, so renaming it "Berlin" would leave a name that does not match its QID. #137 / PR #333 key city facts by QID, so a rename would corrupt those joins.
- Both reviewers agree that additions need a new pinned Wikidata response. The pinned snapshot does not contain the missing cities.
- The adversarial reviewer adds that the planned v0.4 Natural Earth route (Strategy B in `recommendation.md`) would replace any hand-curated include list.
- Resolution:
  - Renames: rejected.
  - Duplicate exclusions: supported.
  - Excluding East Berlin and "Madrid city": an owner call, because it removes Berlin and Madrid entirely.
  - Additions and the tier problem: belong to #151–#153.

### F2. "Borders:" line from shipped geometry

**Accuracy (measured; the reference is reviewer knowledge, an assumption).**
- Exact shared edges give 313 pairs; 156 of 177 countries have at least one neighbour (`gpol_neighbours.py`). Two reviewers reproduced this independently.
- Snapping to 0.001° changes nothing. Snapping to 0.01° adds a false Jordan–Egypt pair.
- 17 of 177 country lines are wrong, or 10 if microstate-only cases are excluded:
  - Niger–Cameroon is a false positive caused by generalization at Lake Chad.
  - Chad–Nigeria is missing for the same reason.
  - Turkey–Azerbaijan (Nakhchivan) touches at a vertex only, so exact edges miss it.
  - Gaza, Gibraltar, Ceuta and Melilla, Saint Martin, the Cyprus sovereign base areas and seven microstate pairs are omitted at 1:110m.
- The wrong lines fall on prominent countries: France, Spain, Italy, Turkey, Egypt and Nigeria.
- No single matching rule fixes all of these. A correct line needs a reviewed override list of about 15–20 entries.

**Fit (read and measured).**
- China's line would be 143 characters, about 6 wrapped rows in the 192 px Classic sidebar (an estimate). `InfoCard` has 21 lines and the country card uses 7.
- Precomposed lines total 7,894 bytes.
- No GPOL format change is needed: the CRC-bound generated `.inc` pattern covers it.

**Overlap (read).**
- Another session claimed #137 on 2026-12-06. Draft PR #333's first slice edits the same builder, `.inc` and card code.
- The owner's 2026-11-16 comment on #137 places "neighbors and other reviewed typed relations" in a later relationship-browser level that depends on reviewed identifiers.

**Exploration claim.** The claim that the line causes more exploration cannot be tested on the host:
- The names would not be clickable.
- Borders are already visible on the globe.
- There is no telemetry.

### F3. Floppy payload limit on the Classic release path

**The gate is real (read).**
- `release.yml:40-42` and `checks.yml:197-203` run `tools/build-os9.sh`. That script always runs `tools/package-floppy.sh` under `set -eu`.
- `tools/floppy_report.py:14,43-45` raises when the payload exceeds 1,200,000 bytes.
- There is a second hard gate. `package-floppy.sh:15-23` formats a 1,474,560-byte HFS image and runs `hcopy`, which fails first once the payload passes about 1.4 MB. Demoting only the Python budget would not remove the block.

**Headroom (measured from the published `.sit` files with `unar`).**

| Release | Payload (bytes) |
|---|---:|
| v0.1.0 | 601,190 |
| v0.1.1 | 625,258 |
| v0.1.2 | 629,748 |
| v0.1.3 | 637,942 |
| v0.1.4 | 638,026 |

Headroom is 561,974 bytes (47%). Growth has been about 9 KB per release.

**Planned growth (read).**
- PR #333 estimates about 2 KB for facts on all 177 countries.
- #181 keeps its atlas external.
- #48, #50 and #31 go to external packs by the owner decision of 2026-11-07.
- No issue read proposes embedding admin-1 regions or other bulk data.

**Unique checks (read, check by check).** The floppy path verifies nothing about a shipping artifact that is not also verified elsewhere:
- `macbinary()` is reused by `package_cd.py:20`.
- The HFS fork round trip is repeated by `package_cd.py:111-130` and by `unar` for the `.sit`.
- Document type and creator checks are stricter in `package_cd.py:138-142`.

**Load-bearing parts (read).** `package-floppy.sh` also produces `PoodleEarth-Finder.bin` and the split licence files. `package-release.sh:14-16,45-50` requires them.

**Dead or stale items (read).**
- `GLOBE_FLOPPY=1` in `os9/CMakeLists.txt:65` has no consumer.
- `os9/CMakeLists.txt:8` still says "OS 9 is the floppy release".

**Owner constraint (read).**
- Accepted ADR 0001 D8 says the floppy build "does not block features in the normal edition".
- `docs/backlog.md:104` keeps the floppy target buildable and in CI.
- Changing the gate's meaning touches that ADR's addendum, so it needs owner approval.

## 5. Updated RICE and sensitivity

| Item | R | I | C | E | RICE | Change from §3 |
|---|---|---|---|---|---|---|
| F1a exclude duplicate Tokyo and Cali | 1.0 | 0.25 | 0.9 | 0.1–0.25 + owner review | 0.9–2.3 | split out; confidence rose after the experiment |
| F1b include list (~20 QIDs, new pin) | 1.0 | 1 | 0.3 | 1–2 + owner identity review and a G4 look | 0.15–0.3 | lower: new pin, editorial list, replaced by the v0.4 route |
| F1c renames | — | — | — | — | reject | breaks QID identity |
| Tier-0 population rule (#153) | 1.0 | 1–2 | 0.5 | unknown (#153 scope) | not estimated | new; owned by #153 |
| F2 borders line | 0.6 | 0.5 | 0.3 | 2–3 incl. overrides | 0.03–0.08 | lower: 10% wrong lines; duplicates #137 |
| F3 floppy gate | 1.0 | 0.25 | 0.8 (that it is not urgent) | 0.5 | 0.4 (low urgency) | impact lower: no block within the horizon read |

**Sensitivity.**
- F1a stays first under any reasonable inputs because its effort is near zero. Its impact is small, so being first does not make it urgent.
- F2 falls to the bottom unless the owner exempts geometry-derived relations from row review. Even then it belongs inside #137.
- F3 rises only if a planned feature would embed more than about 400 KB, or if the owner rules the floppy edition will never return.
- The tier-0 finding has the largest plausible user-visible impact, because it shapes the whole-globe and regional views of Asia (*corrected:* not the initial view, which faces the Atlantic). Its effort is unknown and it sits inside #153's scope, so it cannot be ranked against slices that are already sized.

## 6. Verdicts

| Finalist | Verdict |
|---|---|
| F1 city list | **Worth one further bounded step, owner-gated.** Exclude the two duplicates (Q7473516, Q23696223). Ask the owner about East Berlin and "Madrid city". Reject renames. Put additions and the tier-0 rule to #151–#153, with the evidence above. |
| F2 borders line | **Defer.** Offer it to the owner as an extra decision within #137 / PR #333: may relations derived from the shipped map, captioned as limited to the map's scale, skip row review the way city coordinates do? Do not start parallel work. |
| F3 floppy gate | **Defer.** When Classic packaging is next touched (the v0.1.5 hybrid-disc work), and with owner approval: move the required outputs out of the floppy-named script, make both gates reportable, remove the dead `GLOBE_FLOPPY` define and fix the stale comment. Skip the directory rename unless the owner wants it. |

## 7. Evidence for items that were not finalists

- **City labels and dots.** X11 (`src/platform/x11/main.cpp:799-800`) and Classic (`src/platform/os9/main.cpp:693-694`) pass only previously placed labels as `avoid` for city labels. Country labels also pass `dot_boxes_`. One 640×480 Xvfb capture showed "Istanbul" and "Moscow" crossed by dots. The cheapest test counts city-label boxes that intersect other dots, before and after. The owner's taste decides between fewer labels and occasional overlap.
- **Outside use.**
  - v0.1.4 assets have 3–5 downloads each, with similar counts on `SHA256SUMS` and `RELEASE.json`. The repository has 0 stars, forks and watchers (measured 2026-12-06).
  - No issue tracks an announcement.
  - Whether outside use is a goal before v0.2 is the owner's decision.
- **Classic drag timing.**
  - `show_timing` in `src/platform/os9/main.cpp` reports only settle measurements.
  - The only bare OS 9 settle figure, 991 ms, comes from build `a3a3aea` (2026-11-07). That predates later speedups and features.
  - A small timing-build counter would let one owner session decide #97 slice 3.
- **Tracker drift.** Measured 2026-12-06:
  - 6 of 12 open `status: in review` issues have no open PR.
  - #308, #309 and #310 are merged but still carry `status: ready` and `status: in review`.
  - No open issue carries `needs: hardware`.
  - This is evidence for idea #166.
- **Host build directory.** The default host build directory used in local work had an empty `CMAKE_BUILD_TYPE`. On the drag trace it rendered at 4.7 ms per frame, against 0.34 ms at `-O2` (measured). Timing must not use an unoptimized build.

## 8. Reproduction

From a checkout at `d9f838f`:

```sh
python3 -I docs/research/opportunity-20261206/city_tiers.py .
python3 -I docs/research/opportunity-20261206/gpol_neighbours.py data/countries.gpol
grep -ao Paris data/cities.gplc | wc -l          # 0
gh release download v0.1.4 -p '*.sit' -D <dir> && unar -forks visible <dir>/*.sit   # then stat the forks
```

`city_tiers.py` prints the baseline result (`304 [27, 43, 43, 191] 9641 2cd7ce082879`), confirms it matches the shipped pack, then prints the result with the duplicates excluded (`302 [27, 42, 43, 190] 9584 a0e3f0c337e3`).

**Not run:**
- Any native or G4 check.
- Any change to the production builder or pack in the repository.
- A downloaded public border reference for F2. The reference used was reviewer knowledge.
- A Retro68 build for F3. Payloads were measured from published artifacts.

## 9. Outcome after owner review (2026-12-06)

- **Duplicates:** the owner authorized the two-item exclusion separately from population and identity questions. Tracked as #334, implemented in PR #335 (302 cities). The regression test covers this duplicate selection only. A general same-name-within-distance rule is not a data contract, and #152 forbids merging on name or distance alone.
- **Population tiers, East Berlin and Madrid:** the bounded proposal is in [city-tiers-interim-153.md](city-tiers-interim-153.md). It separates a display-name correction ("Madrid city", same entity) from substituting a different entity (East Berlin → Berlin).
- **Borders line and floppy gate:** deferred by the owner. The other items in §7 are recorded findings, not work in progress.
