# Interim city tiers: a bounded proposal for #153

Research proposal for [#153](https://github.com/jackwillis/poodle-earth/issues/153) · 2026-12-06, revised the same day after owner review · Claude (Claude Code) · host-only; no population, tier or pack change

> **Status: proposal, unadopted.** This document changes no population, tier, pack or runtime behaviour. It describes an **experimental display policy** for the current Wikidata city pack and asks whether to try it before the planned city-data work (#151, #152, #153) replaces the pack.
>
> The policy does **not** make populations comparable. It only limits how many names one country can contribute at whole-globe and regional zoom.
>
> All views are Linux x86-64 X11 under Xvfb with host fonts. None is hardware evidence.

| Pinned inputs | |
|---|---|
| Pack and builder | `main` at `d9f838f` with the duplicate exclusions of #334 / PR #335 (302 cities). The Madrid (#337) and Berlin (#339) changes do not alter any tier discussed here. |
| Retained snapshot | `data/wikidata-cities-large-20261102.json` (SHA-256 `88958f1d…`), the source of every shipped value |
| Current Wikidata | Entities read 2026-12-06 through `wbgetentities`, for classes, qualifiers and area (P2046) only; not a pin |
| Natural Earth | `ne_10m_populated_places.zip` 5.1.2, SHA-256 `cd149186…`, as locked in `atlas/sources.lock.json` (public domain) |

## 1. How tiers decide what users see

- **Tier assignment.** The builder gives each selected city a population tier from the snapshot's largest best-rank population: 0 if at least 10,000,000, 1 if at least 5,000,000, 2 if at least 2,500,000, otherwise 3 (`tools/places-builder/build_places.py`, `TIER_FLOORS`).
- **Tier visibility.** `max_place_tier` (`src/render/places.cpp:37`) names tiers up to 0, 1, 2 or 3 as the globe radius grows past 0.8, 1.4 and 2.6 times the window's shorter side. Home is 0.4, and each wheel step multiplies it by 1.1. So 8 wheel steps reach tier 1 and 14 reach tier 2.
- **Collisions.** Label priority is `-tier`, with ties in pack order, which is ascending Q number (`src/data/places.cpp:69`, `include/globe/label_layout.hpp:24`). A lower tier wins a label collision, and within a tier the lower Q number wins.
- **Country labels first.** Country labels are placed before city labels on both frontends.

The home view is centred at 20°N 0°E and names São Paulo, Moscow and Istanbul. The effects below appear when the globe is turned or zoomed, not in the initial view.

## 2. The exact algorithm

**The rank cap is a floor on the tier number, not a tier assignment.** A city is never named earlier than its population tier allows. It can only be named later.

```
input:  the selected cities S (after the 1,000,000 floor, the 30-per-country cap and EXCLUDED)
for each city c in S:
    p(c)   = the snapshot population used today (largest best-rank P1082)
    k(c)   = the per-country cap's key: the snapshot's P17 country, or c's own item if it has none
    pop_tier(c) = 0 if p(c) >= 10e6, 1 if >= 5e6, 2 if >= 2.5e6, else 3      # unchanged
    rank(c) = 1 + |{ d in S : k(d) = k(c) and (p(d) > p(c) or (p(d) = p(c) and qid(d) < qid(c))) }|
    floor(c) = 0 if rank(c) <= 2, 1 if rank(c) <= 6, else 2                    # floors (2, 6)
    tier(c)  = max(pop_tier(c), floor(c))                                      # demotion only

optional promotion, applied after the cap:
    if rank(c) = 1 and p(c) >= 5e6: tier(c) = 0
```

- **Tie handling.** The ranking order is the per-country cap's own order: population descending, then lower Q number first. Equal populations therefore rank deterministically. A floor never lowers a tier number, so `floor = 2` leaves a tier-3 city at tier 3. Label collisions keep the existing rule: lower tier first, then lower Q number.
- **Inputs.** Only the retained snapshot. There is no new data, no format change and no runtime change. In the builder, the rule is a few lines after `select_large` picks its cities.
- **Reproduce.** `python3 -I docs/research/opportunity-20261206/city_tiers_153.py <root> <ne_10m_populated_places.dbf> <cache.json>` implements exactly this and prints the tables below. The root must be a checkout that includes #335.

**Representative examples.** Area and people per km² come from current Wikidata P2046 and are context only (§4). The rule does not use them.

| City | Country rank | Population used | Area km², people/km² | Tier now | Cap (2, 6) | Cap + promotion |
|---|---:|---:|---|---:|---:|---:|
| Shanghai | 1 | 24.87M | 6,341, 3,922 | 0 | 0 | 0 |
| Beijing | 2 | 21.89M | 16,411, 1,334 | 0 | 0 | 0 |
| Shenzhen | 5 | 17.49M | 1,997, 8,759 | 0 | 1 | 1 |
| Hangzhou | 11 | 11.94M | 16,854, 708 | 0 | 2 | 2 |
| Baoding | 12 | 11.54M | 22,185, 520 | 0 | 2 | 2 |
| Harbin | 17 | 10.01M | 53,076, 189 | 0 | 2 | 2 |
| Wenzhou | 19 | 9.57M | 12,065, 793 | 1 | 2 | 2 |
| Tokyo | 1 | 14.26M | 2,194, 6,502 | 0 | 0 | 0 |
| Seoul | 1 | 9.67M | 605, 15,974 | 1 | 1 | 0 |
| New York City | 1 | 8.80M | 1,213, 7,256 | 1 | 1 | 0 |
| Sydney | 1 | 5.45M | 12,145, 449 | 1 | 1 | 0 |
| Melbourne | 2 | 5.35M | 9,993, 535 | 1 | 1 | 1 |

**Totals.**

| Rule | Tiers 0/1/2/3 | Tiers changed |
|---|---|---|
| Current | 27/42/43/190 | — |
| Cap (2, 6) | 12/33/67/190 | 28, all Chinese (China moves from 17/13/0/0 to 2/4/24/0) |
| Cap (2, 6) + promotion | 30/15/67/190 | 46: the same 28 plus 18 countries' largest cities |

## 3. Two outcomes, two rules

| Outcome | What is wrong today | Rule that addresses it | Rule that does not |
|---|---|---|---|
| **Excessive label density.** One country claims most names at whole-globe and regional zoom. | 17 of the 27 tier-0 cities and all 30 Chinese cities are tier 0 or 1. Turned to Asia at whole-globe zoom, five Chinese names appear, but not Shanghai: Hangzhou (Q4970) wins the collision with Shanghai (Q8686) by Q-number order. | **Demotion-only cap.** It changes the East Asia views only. | Promotion leaves East Asian density unchanged. |
| **Useful geographic coverage.** Every region gets some named cities at whole-globe zoom. | The whole globe turned to the Americas names no city. New York City (8.8M) and Mexico City (9.2M) are below 10M. | **Promotion.** It changes whole-globe views only. | The cap never names a city earlier. |

**Measured with pixel comparison** (`magick compare -metric AE`) of the views in §5:
- The cap changes only the three East Asia views. All six Europe and Americas views are pixel-identical to current.
- Promotion changes only the three whole-globe views. The 8- and 14-step views are pixel-identical with and without it, because the promoted cities are already tier 1 and named from 8 steps.

**Promotion's coverage gain is limited by country labels.** At whole-globe zoom it adds New York City, Bogotá, Lima, Kabul, Bangkok, Baghdad, Nairobi and Abidjan. It does not add London, Mexico City, Cairo or Seoul: "United Kingdom", "Mexico", "Egypt" and "South Korea" are placed first and take the space.

## 4. Geographic extent of the cited populations

**An administrative class does not establish that a population is unsuitable for a city label.** What matters is the area the figure covers and how much of that area is urban. The snapshot carries neither, so the table uses current Wikidata area as context.

| Item | Extent the figure describes | Suitable for a city label? |
|---|---|---|
| Shenzhen Q15174 | Prefecture-level city, 1,997 km², about 8,800 people/km²; essentially all urban | Yes. The cap demotes it to tier 1 by rank, not because its figure is wrong. |
| Shanghai Q8686 | Direct-administered municipality, 6,341 km², about 3,900/km²; largely urban | Largely yes |
| Lagos Q8673 | Metropolitan area, 1,171 km², about 12,900/km² | Yes. Natural Earth's `POP_MIN` of 1,536 is the outlier here. |
| Tokyo Q1490 | Tokyo Metropolis, 2,194 km², about 6,500/km², including the Tama area | Largely yes |
| Istanbul Q406 | Province-wide metropolitan municipality, 5,343 km², about 2,900/km² | Largely yes |
| Beijing Q956, Tianjin Q11736 | Municipalities of 16,411 and 11,920 km², about 1,300 and 1,200/km², with large rural districts | Partly. The figures overstate the urban settlement (Natural Earth `POP_MIN` 7.5M and 3.8M). |
| Baoding Q58584 | Prefecture-level city, 22,185 km², about 520/km²; mostly rural counties | No. The settlement is about 1.0–1.1M by Natural Earth. |
| Harbin Q42956 | Sub-provincial city, 53,076 km², about 190/km² | No. The urban settlement is about 3.2–3.6M by Natural Earth. |
| Wenzhou Q42635, Quanzhou Q68695, Nanyang Q404763 | Prefecture-level cities of 11,000–27,000 km², 370–790/km² | No |
| Sydney Q3130 | 12,145 km², about 450/km²; the statistical area includes national parks | Yes, despite the low density |

Two facts follow:
- Neither class nor density settles suitability. Sydney is low-density and suitable; Shenzhen is a prefecture-level city and suitable.
- Dated statements do not fix the unsuitable figures. Picking the latest dated best-rank statement changes 2 of 302 tiers, because the figures are already recent census totals for the units the items describe.

Natural Earth's settlement figures would change 87 tiers (`POP_MIN`) or 95 (`POP_MAX`), and they have their own quirks. Population comparability therefore remains #153's real deliverable, and the cap does not claim to deliver it.

## 5. Visual comparison

Identical views, Release host builds of the same tree with only the tier column changed (scratch packs, not committed). Each image has one row per rule and one column per zoom level: whole globe, 8 wheel steps (tiers 0–1) and 14 wheel steps (tiers 0–2). The rows are current, demotion-only cap (2, 6), cap (2, 6) plus promotion, and the rejected cap (2, 6, 12).

- [East Asia, centred 40°N 120°E](opportunity-20261206/views/city-tiers-153-ea.png)
- [Europe, centred 50°N 10°E](opportunity-20261206/views/city-tiers-153-eu.png)
- [Americas, centred 40°N 100°W](opportunity-20261206/views/city-tiers-153-am.png)
- [Whole globe at `--size 640x480`, current against cap plus promotion](opportunity-20261206/views/city-tiers-153-640x480-whole-globe.png)

What the East Asia image shows:

| Zoom | Current | Cap (2, 6) |
|---|---|---|
| Whole globe | Harbin, Hangzhou, Shenzhen, Xi'an, Beijing; no Shanghai | Beijing and Shanghai |
| 8 wheel steps | About ten names, including Wenzhou and Quanzhou | Beijing, Shanghai and Shenzhen, beside Seoul, Hanoi and Ho Chi Minh City |
| 14 wheel steps | About 16 Chinese names; Shanghai unlabelled | The same coverage (Harbin, Changchun, Shenyang, Qingdao, Ningbo and others) in the tier-2 face, now with Shanghai |

The rejected cap (2, 6, 12) thins the 14-step view to six Chinese names and leaves the large urban areas of Shenyang, Nanjing and Harbin unlabelled. That is why the recommended cap stops at two floors.

At 640×480, promotion adds whole-globe names without visible overlap in these host renders. G4 fonts and metrics may differ.

Reproduce one panel:

```sh
xvfb-run -a -s '-screen 0 1024x768x24' sh -c '<build>/poodle-earth --script docs/research/opportunity-20261206/traces/ea_z14.txt --finish-refinement & sleep 8; import -window root view.png'
```

Traces: `traces/{ea,eu,am}_z{0,8,14}.txt`, with the region centred by arrow keys and zoomed by wheel steps.

## 6. Recommendation

**Try the demotion-only cap with floors (2, 6) as an experimental display policy. Do not add promotion.**

Why the cap:
- It fixes the most visible density defect. Shanghai, the largest city in the pack, is labelled at every East Asia zoom shown, and the administrative totals of Hangzhou, Wenzhou and Quanzhou no longer fill the whole-globe and 8-step views.
- It keeps close-zoom coverage.
- Its effect is confined: every non-East-Asian view is pixel-identical.
- It changes 28 tiers using data already pinned, so it is small, deterministic and easy to remove.

Why no promotion:
- Its benefit is a handful of whole-globe names.
- Country labels block its best-known additions.
- It adds a second ranking criterion on the same non-comparable populations.
- Coverage is better decided with the replacement data. That data also fixes cities missing from the selection, such as Paris and Delhi, which no tier rule can name.

Is a temporary rule justified before the replacement? Yes, narrowly:
- The planned replacement (#151–#153, milestone v0.4) has no date.
- The pack ships in every release before then.
- The rule costs one builder change, re-pinned tests and one G4 look.

Remove the rule when the catalog-based selection replaces the Wikidata pack. Do not tune it further in the meantime.

**Leaving tiers unchanged** remains acceptable if the G4 look shows the current East Asia views are not a problem at 640×480. In that case, record that on #153 and close the experiment.

## 7. Decisions for the owner

1. Try the cap with floors (2, 6), or leave tiers unchanged until the data replacement?
2. If tried: is one G4 look at the three East Asia views the acceptance test?

If tried, the implementation slice is:
- the floor in the builder after `select_large`;
- re-pinned `tests/test_place_builder.py`, with a test that fails if any country has more than two tier-0 or six tier-0-or-1 cities;
- a regenerated `data/cities.gplc`;
- updated tier counts in `docs/place-format.md` and `data/SOURCES.md`.

Madrid's display name and Berlin's replacement were decided separately on 2026-12-06 and are in #337 / PR #338 and #339 / PR #340.

**Not run:**
- No G4 or Classic run.
- No change to the repository builder or pack; the variant packs existed only in scratch builds.
- Host fonts are not G4 fonts.
