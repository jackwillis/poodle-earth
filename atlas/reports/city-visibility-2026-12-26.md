# Which city dots to show at each zoom

2026-12-26, for #38 (city visibility), with a note for #151 (capitals). Host study only: no pack, tier, or
reader code changes, and nothing here is approved. It extends the ranking section of
[the coverage report](coverage-2026-12-26.md) with fixed cameras, more rules, turning, and cost.

## In short

- **Limiting dots by the size classes the pack already has is what frees country names.** At the whole globe,
  names shown go from 15.1 to 23.6 in a 480×440 window. After that, changing the ranking moves the figure by
  less than 0.5.
- **The ranking decides which cities are left.** With today's population order, the 31 cities of the first class
  include none in North America, so limiting dots without changing the order empties that continent.
- **A minimum distance in pixels adds little.** It gains up to 0.7 country names, loses familiar cities, and makes
  dots come and go while the globe turns. Limiting by class never does that.
- **Distance alone, without classes, is a real alternative.** At 28 pixels it keeps a dot in 26 countries per
  whole-globe view, against 8 to 16 by class, with 23.4 country names. Its cost is the most dots coming and going
  (8%) and the most computing.
- **At the closest zoom nothing differs,** because every rule shows all 323 cities there.

## What was compared

Five orders of the same 323 cities, each cut into today's class sizes (31, 78, 127, 323 in total), so every order
has the same budget:

| Order | Rule |
| --- | --- |
| Population | Today's order |
| Isolation | Distance to the nearest larger city |
| Natural Earth | The zoom at which Natural Earth first shows the city |
| Natural Earth and isolation | The better of a city's two places in those orders |
| Natural Earth, 400 km apart first | Natural Earth's order, with cities near an earlier one moved back |

Six rules for dots: every city (today); by class, as names already are; by class and at least 18, 28 or 40 pixels
apart; and 28 pixels apart without classes. Each uses only the current view, never the previous one.

The cameras are 12 named views of inhabited regions and a 90-point grid, in windows of 480×440 and
1000×860, at globe radius 0.45, 0.9, 1.8 and 3.5 times the shorter side. The program uses the reader's own
projection and label placer with Liberation Sans. Grid and larger window agree on direction with the tables
below, which are the 12 named views at 480×440.

## Results, one measure at a time

**Country names shown, mean per view**

| Dots | Whole globe (0.45) | Continent (0.9) | Region (1.8) | Closest (3.5) |
| --- | --- | --- | --- | --- |
| Every city (today) | 15.1 | 18.8 | 9.9 | 4.7 |
| By class, population | 23.6 | 22.2 | 10.5 | 4.7 |
| By class, isolation | 23.7 | 22.3 | 10.5 | 4.7 |
| By class, Natural Earth | 23.8 | 22.4 | 10.6 | 4.7 |
| By class, Natural Earth and isolation | 23.7 | 22.1 | 10.5 | 4.7 |
| By class, Natural Earth, 400 km apart first | 23.9 | 22.4 | 10.5 | 4.7 |

**Familiar cities shown.** Share of 46 hand-listed cities in view that have a dot. The list was written before the
first run, but it resembles Natural Earth's own taste, so it is weak evidence for that order.

| By class, order | 0.45 | 0.9 | 1.8 |
| --- | --- | --- | --- |
| Population | 31% | 77% | 91% |
| Isolation | 46% | 78% | 91% |
| Natural Earth | 63% | 98% | 100% |
| Natural Earth and isolation | 59% | 98% | 100% |
| Natural Earth, 400 km apart first | 62% | 93% | 93% |

**Clearance.** Names lying over another city's dot, and pairs of dots under 18 pixels apart, at 0.45:

| Dots | Names over dots | Close pairs |
| --- | --- | --- |
| Every city (today) | 5.5 | 810 |
| By class, population | 1.0 | 22.8 |
| By class, isolation | 0.2 | 0.3 |
| By class, Natural Earth | 0.4 | 3.1 |
| By class, Natural Earth and isolation | 0.4 | 1.8 |
| By class, Natural Earth, 400 km apart first | 0.2 | 1.5 |

**Turning.** Share of items that appear or vanish when the globe turns so its middle moves 8 pixels, counting
only places in view before and after, at 0.45 and 0.9:

| Dots | Dots | City names | Country names |
| --- | --- | --- | --- |
| Every city (today) | 0% | 7–11% | 9–13% |
| By class, any order | 0% | 8–21% | 6–16% |
| By class and 18–40 px apart | 0–5% | 8–27% | 5–15% |
| 28 px apart only | 3–8% | 9–33% | 8–17% |

City names already change as the globe turns, and no rule here cures that. It is a matter for the label placer.

**Cost of choosing dots,** on one Linux host, not a Power Mac: 3.6 µs a view for every city at 0.45, 0.35 by class,
0.38–0.47 by class with a distance, and 5.3–5.6 by distance alone. Drawing fewer dots saves more, unmeasured.

## Pictures

Same camera in each picture, 640×480, all refined. The reader was built in a scratch copy with each order.

![Whole globe](images/city-visibility-globe-2026-12-26.png)
![North America](images/city-visibility-continent-2026-12-26.png)
![East Asia](images/city-visibility-region-2026-12-26.png)

## Judgement by order

- **Population:** no data change. Keeps clusters in China and India and leaves North America without dots at the first class.
- **Isolation:** best spread and fewest clusters. Shows Calgary and Manaus on the whole globe but not Paris or Beijing.
- **Natural Earth:** most familiar and simple to state. It is one cartographer's judgement, and 13 of the 323
  cities have no match in it. Some close pairs stay.
- **The two mixtures:** between their parts on most measures. Neither gain is large enough here to justify a
  second rule.

## The proposed capitals

The 76 capitals proposed for #151, added to the 323 in the last class, 12 named views at 480×440:

| Dots | Country names, 323 cities | With the capitals |
| --- | --- | --- |
| Every city, 0.45 | 15.1 | 12.4 |
| Every city, 0.9 | 18.8 | 16.9 |
| By class, 0.45, 0.9 and 1.8 | 23.6, 22.2, 10.5 | the same |
| Either, 3.5 | 4.7 | 4.5 |

So under today's rule the capitals would push out more country names, and limiting dots by class first avoids
that. The other side: in the last class, a new capital is invisible until the closest zoom. Showing one sooner
means giving it a higher class, which takes a place from another city or enlarges the class.

## Decisions for the owner

1. Should dots follow the classes, as names do? Every city would still be found by search and appear at the
   closest zoom. **The smallest slice is this alone,** with no pack change: one shared
   test used by the three functions that go over all cities (`PlaceScene::draw`, `dot_boxes` and `pick`), so a
   hidden city neither pushes names away nor answers a click, plus the selected city always shown.
2. If so, which order fills the classes? This changes pack data. Making the first change with today's order is
   possible, but it leaves North America empty on the whole globe.
3. **Changing nothing** keeps every dot at every zoom, at the cost of the missing country names in the first table.

## Limits

One font on one host. No Mac OS 9 or NetBSD run, no real drag, one turning direction, and no reader's opinion.
The measures count labels; they do not say whether a map reads well.

## Reproduce

```sh
python3 atlas/research/city_visibility.py CACHE BUILD/libglobe_core.a FONTS atlas/reports/city-visibility.json
python3 atlas/research/city_visibility.py CACHE BUILD/libglobe_core.a FONTS \
  atlas/reports/city-visibility-with-capitals.json --capitals capital-candidates.json
```

`CACHE` holds the locked Natural Earth archives and `FONTS` the Liberation Sans files.
`capital-candidates.json` comes from the capital study for #151. All figures except `ns` repeat exactly.
