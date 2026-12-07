# Interim city tiers: a bounded proposal for #153

Research proposal for [#153](https://github.com/jackwillis/poodle-earth/issues/153) · 2026-12-06 · Claude (Claude Code) · host-only; no population, tier or pack change

> **Status: proposal, unadopted.** This changes no population, tier, pack or runtime behaviour. It asks the owner whether an interim display-rank rule may ship before the planned city-data work in #151, #152 and #153. All views are Linux x86-64 X11 under Xvfb. None is hardware evidence.

| Pinned inputs | |
|---|---|
| Pack and builder | `main` at `d9f838f` with the duplicate exclusions of #334 / PR #335 (302 cities). The tier-0 set is the same with or without them. |
| Retained snapshot | `data/wikidata-cities-large-20261102.json` (SHA-256 `88958f1d…`), the pin for every shipped value |
| Current Wikidata | Entities read 2026-12-06 through `wbgetentities`, for classes, qualifiers and P131 only; not a pin |
| Natural Earth | `ne_10m_populated_places.zip` 5.1.2, SHA-256 `cd149186…`, as locked in `atlas/sources.lock.json` (public domain) |

## 1. What users see today

The whole-globe home view is centred at 20°N 0°E (`src/core/app.cpp:18`). It shows the Atlantic, Europe and Africa. Its settled frame names three cities: São Paulo, Moscow and Istanbul.

The tier problem is therefore **not** visible in the initial view. It appears when the user turns the globe or zooms. Tier visibility follows `max_place_tier` (`src/render/places.cpp:37`): tier 0 below a radius/side ratio of 0.8, tier 1 below 1.4, tier 2 below 2.6, tier 3 above. Home is 0.4, and each wheel step multiplies it by 1.1.

| View (trace in `opportunity-20261206/traces/`) | City names drawn in the shipped pack |
|---|---|
| Whole globe turned to the Americas (`globe_americas.txt`) | none |
| Whole globe turned to Asia (`globe_asia.txt`) | Moscow, Karachi, Mumbai, Bengaluru, Lagos, Harbin, Beijing, Xi'an, Tokyo, Hangzhou, Shenzhen |
| East Asia, 8 wheel steps, tiers 0–1 (`ea_w8.txt`) | Harbin, Beijing, Seoul, Zhengzhou, Hangzhou, Wenzhou, Quanzhou, Shenzhen, Hanoi, Ho Chi Minh City |
| East Asia, 14 steps, tiers 0–2 (`ea_w14.txt`) | about 16 Chinese names, including Nanyang, Shijiazhuang and Wenzhou; Shanghai's dot is unlabelled |
| Europe, 8 / 14 steps | London, Moscow, Istanbul, Cairo / Saint Petersburg, "Madrid city", Rome, Istanbul, Casablanca |
| North America, 8 / 14 steps | New York City, Mexico City / Chicago, Toronto |

Shanghai loses its label because label priority is `-tier`, with ties broken by input order (`src/data/places.cpp:69`, `include/globe/label_layout.hpp:24`). The pack stores cities in QID order, so Hangzhou (Q4970) is placed before Shanghai (Q8686) within tier 0.

Reproduce a view:

```sh
xvfb-run -a -s '-screen 0 1024x768x24' sh -c '<build>/poodle-earth --script docs/research/opportunity-20261206/traces/ea_w14.txt --finish-refinement & sleep 8; import -window root view.png'
```

## 2. What each problematic population describes

`python3 -I docs/research/opportunity-20261206/city_tiers_153.py <root> <ne dbf> <cache>` prints the table for every tier-0 city.

- **20 of the 27 tier-0 items are administrative units with rural territory.** Their current Wikidata classes are:
  - Chinese direct-administered municipality: Shanghai, Beijing, Tianjin.
  - Sub-provincial or prefecture-level city: 14 items, including Chengdu, Guangzhou, Baoding and Harbin.
  - Istanbul: a metropolitan municipality in Turkey, province-wide.
  - Ho Chi Minh City: a province-level municipality of Vietnam.
  - Lagos: a metropolitan area.

  Their figures are the 2020–2024 totals for the whole unit. Baoding's 11.5M includes rural counties; Natural Earth gives the settlement 1.0–1.1M.
- **Tokyo (Q1490) is the Tokyo Metropolis**, a prefecture. Its 14.26M covers the whole metropolis. No flagged class marks it.
- **The other six tier-0 items carry city-proper figures:** Mumbai, Karachi, Moscow, Bengaluru, São Paulo and Lahore.
- Across all 302 selected items, 67 carry one of these administrative classes. All 30 Chinese items are in tier 0 or 1.

## 3. Would dated statements solve it?

**No.**
- Choosing the latest dated best-rank statement leaves 300 of 302 tiers unchanged.
- The figures are already recent census values for the entity the item describes. The defect is which entity the figure measures, not its date.
- Separating city from unit would need a settlement-level figure. The Chinese items do not carry one in a consistent form.

Natural Earth's figures are a settlement-level alternative, but replacing the tier source with them is not an interim step:
- `POP_MIN` would move 87 of 302 tiers.
- `POP_MAX` would move 95.
- Both have their own quirks. `POP_MIN` gives Lagos 1,536. #152 already warns that `POP_MAX` is metro-oriented and mixed-date.
- 17 selected items have no Natural Earth join.

## 4. Smallest defensible interim rule

**Rule C, a country-local display-rank cap.** Within each country, rank the selected cities by the same snapshot population. A city's tier becomes the larger of its population tier and a rank tier:

| Country rank | Rank tier |
|---|---|
| 1–2 | 0 |
| 3–6 | 1 |
| 7–12 | 2 |
| 13+ | 3 |

The table of rank tiers is the whole rule.

Why the rule is defensible:
- It makes no new population claim. `docs/place-format.md:11` already defines the tier as "a display rank for choosing which names to draw by zoom, not a population or a ranking claim".
- It uses only the retained snapshot.
- It changes no format or runtime code: about ten lines in `select_large`, plus re-pinned tests.
- It never promotes a city. It only limits how many names one country can claim at each zoom level.

Effect, measured from the snapshot:
- Exactly 28 tiers change, all of them Chinese.
- Tiers move from 27/42/43/190 to 12/33/49/208.
- China moves from 17/13/0/0 to 2/4/6/18, which is comparable to other large countries.
- Tier 0 becomes Shanghai, Beijing, Mumbai, Bengaluru, Karachi, Lahore, Istanbul, Lagos, Moscow, Tokyo, Ho Chi Minh City and São Paulo.

Two smaller versions were rejected:

| Version | Problem |
|---|---|
| A: cap only tier 0 | Moves the crowding to tier 1: 28 of 57 tier-1 cities would be Chinese |
| B: cap tiers 0–1 | Leaves 24 Chinese names at tier 2 |

**Effect on views** (scratch builds with A, B and C packs; repository unchanged):

| View | Shipped | Rule C |
|---|---|---|
| Whole globe, Asia | Harbin, Beijing, Tokyo, Hangzhou, Shenzhen | Beijing, Tokyo, **Shanghai** |
| East Asia, 8 steps | six Chinese names including Wenzhou, Quanzhou | Beijing, Shanghai, Shenzhen, beside Seoul, Hanoi, Ho Chi Minh City |
| East Asia, 14 steps | about 16 Chinese names | Beijing, Zhengzhou, Xi'an, Chengdu, Wuhan, Shanghai |
| Europe, North America, Africa, Americas | — | unchanged; no non-Chinese row changes |

**What rule C does not fix:**
- **Ranking within China still uses administrative totals.** Baoding stays in tier 2 at rank 12, while Qingdao and Nanjing drop to tier 3. Only a settlement-level population fixes that.
- **The whole-globe Americas view still names no city.** New York City (8.8M) and Mexico City (9.2M) fall below the 10M floor. An optional second rule would promote each country's largest city to tier 0 when it is at least 5M. That adds 18 tier-0 cities, among them New York City, Mexico City, London, Cairo, Seoul, Lima and Bogotá. It is a taste decision about whole-globe density on a 640×480 G4 screen, so it is listed separately and not recommended blind.
- Missing cities (Paris, Delhi and others) are a selection problem in the query, not a tier problem.

## 5. East Berlin and Madrid: name correction or different entity

| Record | What the item is (Wikidata, 2026-12-06) | Display-name correction? |
|---|---|---|
| "Madrid city" Q116170766, tier 2 | "capital and largest city of Spain", located in the municipality Q2807; population 3,332,035 (2024) qualified as applying to the city | **Yes.** Showing "Madrid" for the same QID, coordinates and population changes only display text. It needs a reviewed QID-keyed label override in the builder, which does not exist today. Substituting Q2807 (the municipality) would be a different entity, and it is not in the snapshot. |
| "East Berlin" Q56037, tier 3 | "former Soviet sector of Berlin and capital of the GDR"; dissolved 1990-10-02; replaced by Q64 Berlin; population 1,279,212 (1989); country Q16957 (the GDR) | **No.** A "Berlin" label would sit on a record whose QID, country and population all describe East Berlin. Showing Berlin means substituting Q64, which needs a new pinned response. The alternative is excluding Q56037, which leaves Berlin unshown. |

## 6. Fit with the planned city-data work

The planned route (#91 research, `atlas/reports/recommendation.md`) is:
- a Natural Earth-based catalog;
- capitals reviewed under #151;
- duplicates adjudicated under #152;
- population comparability and country-local calibration under #153.

Rule C fits that route:
- **It lives only in the current Wikidata builder.** It is discarded when the catalog route replaces the pack.
- **It keeps inclusion separate from label visibility**, as #153 item 3 requires. Which cities ship does not change, only the zoom at which they are named.
- **It is a simple instance of the country-local idea in #153 item 2.** The calibrated spatial rule and threshold remain #153's real deliverable.
- **It does not settle population comparability** (#153 item 1). It avoids depending on it.

## 7. Decisions for the owner

1. Should rule C ship as an interim display-rank change, before #151–#153 are complete? It would be a production pack change, outside #153's current research-only scope guard.
2. If yes, should the rank thresholds 2 / 6 / 12 be judged on the G4? The existing tier floors were "first guesses for the owner to judge on the G4".
3. Should the optional largest-city promotion be added?
4. Madrid: should the builder carry a reviewed label override for Q116170766?
5. East Berlin: keep it, exclude it, or substitute Q64 with a new pinned response?

If the answer to 1 is yes, the smallest implementation slice is:
- the rank cap in `select_large`;
- re-pinned `tests/test_place_builder.py`, with a test that fails if any country has more than two tier-0 cities;
- regenerated `data/cities.gplc`;
- updated tier counts in `docs/place-format.md` and `data/SOURCES.md`;
- one G4 look at East Asia, whole-globe and close.

**Not run:**
- No G4 or Classic run.
- No change to the repository builder or pack.
- The A/B/C packs existed only in scratch builds.
