# Main rivers and biome names: what the approved sources give

2026-12-26, for #53 (atlas data) and #52 (atlas production). Build-time research: no pack, format or reader change, and
no river or feature is approved. The format question is separate: see
[river layer options](../../docs/research/river-layer-options.md).

## Rivers

**Source.** Natural Earth 1:50m rivers and lake centre lines, public domain, already pinned by checksum in
`atlas/sources.lock.json`. It has 478 records. Its 110m rivers would fit the atlas's 110m coast better, but that
file is not pinned and was not fetched.

**Selection.** The source's `SCALERANK` alone breaks rivers apart, so three rules are added:

1. **Whole rivers.** If one part of a river is within the rank limit, all its parts in the same connected system come.
2. **Joined ends.** The source's parts often miss each other by up to 1 km. Ends within 1 km count as joined.
3. **Complete systems.** A system that stops at a river not chosen, without reaching the sea, brings that river too.
   At rank 3 this adds the Yenisey below the Angara, and the Paranaíba and Grande above the Paraná.

Canals are left out (4 records). A line through a lake keeps its own class, `lake`, apart from `river`.

| Rank limit | Named rivers | Connected systems, by rank alone → with the rules | Reach the sea | Systems if lake lines are dropped |
| --- | --- | --- | --- | --- |
| 2 | 45 | 21 → 16 | 16 | 43 |
| 3 | 82 | 42 → 30 | 28 | 90 |
| 4 | 124 | 57 → 48 | 46 | 142 |
| 5 | 170 | 76 → 73 | 68 | 201 |

- At ranks 3 and 4, the two systems that do not reach the sea are the Niagara and the St. Clair, which join lakes.
- **Lake lines are needed.** Without them, a river falls apart at every reservoir.
- Rank 2 has no Volga, Niger, Ganges, Indus or Yellow River. Rank 3 has them, but no Rhine, Dnieper, Tigris, Orange or
  Seine. Rank 4 adds those.
- The source gives no direction of flow. "Reaches the sea" means that some open end lies within 5 km of the 50m coast.

**Size.** Points are simplified within a tolerance; ends and meeting points always stay. The tolerance of 0.05 degrees is
about 5.5 km, near one pixel at the closest zoom measured for #38. Bytes leave out the 24-byte header and the credit text.

| Rank limit | Points, full → 0.05° | Bytes in today's line layout, full → 0.05° | Bytes with point differences, 0.05° |
| --- | --- | --- | --- |
| 2 | 5,706 → 1,452 | 23,416 → 6,400 | 4,639 |
| 3 | 9,961 → 2,629 | 41,036 → 11,708 | 8,506 |
| 4 | 13,634 → 3,600 | 56,244 → 16,108 | 11,773 |
| 5 | 17,086 → 4,556 | 70,612 → 20,492 | 15,023 |

Simplifying saves far more than a new point encoding. General compression saves about 5%.

**Memory and time.** Today's reader keeps 24 bytes a point and 32 a line in memory. Rank 3 at 0.05° therefore adds
72,632 bytes to a 241,912-byte scene. Drawing all lines of the moving view took 18 to 19% longer with rank 3 and about 25% with
rank 4, on a Linux host. Nothing was measured on the G4.

**Fit with the coast.** Of 59 mouths at rank 3, 50 lie more than 10 km from the 110m coastline the atlas draws, and 14
more than 50 km. Of the 50, 41 stop short on land and 9 run into the sea. The pictures show it only at the closest zooms.

![Rank 3 and rank 4](images/main-rivers-2026-12-26.png)
![Closest views, rank 3](images/main-rivers-close-2026-12-26.png)

These come from a scratch copy of the reader, with the Natural Earth city classes of #453. The color is a placeholder.

**Identity.** Natural Earth's Wikidata items help to match, but they are not identities:

- One river can have several items: Yangtze, Jinsha, Tongtian and Tuotuo; or "Paraná" and "Paraná River".
- One item can stand on two rivers: parts of `Q118771`, "Negro", lie about 4,000 km apart, in Brazil and Argentina.
- Of the 82 rivers at rank 3, 73 have an item, and all 73 items also occur in the 10m source. So one river can be linked
  across two levels of detail, after review.

## Biome names

RESOLVE Ecoregions 2017 (CC BY 4.0, already pinned) names 14 biomes. The map merges them into four classes to color
land. The biome grid was built by the same rule as the shipped grid, and merging it gives **the shipped file byte for byte**.

| Drawn as | The source's biomes |
| --- | --- |
| Forest | Tropical & Subtropical Moist Broadleaf; Tropical & Subtropical Dry Broadleaf; Tropical & Subtropical Coniferous; Temperate Broadleaf & Mixed; Temperate Conifer; Boreal Forests/Taiga; Mangroves |
| Grass and shrub | Tropical & Subtropical, Temperate, Flooded, and Montane Grasslands; Mediterranean Forests, Woodlands & Scrub |
| Desert | Deserts & Xeric Shrublands |
| Tundra | Tundra |

- **Size:** 4,517 bytes for the 14 biomes, against 3,607 for the four classes, plus 465 bytes of names.
- **Do not name the color.** Around the Mediterranean the map draws grass and shrub where the source says "Mediterranean
  Forests, Woodlands & Scrub". A name shown to a reader must come from the biome grid.
- **It is not land cover.** RESOLVE maps the biome a place belongs to, not what grows there now. Farmland counts as forest.
- One cell is about 111 km, so a name near a border or coast can be wrong. Rock and ice have no biome.

**For a reader feature it would still need:** owner approval, the 14-value grid as data (the format's meaning of a value
changes, so its document must too), a place to show the name, wording that says "biome" and gives the credit, and a rule for
cells without one.

## Reproduce

```sh
python3 atlas/research/main_rivers.py CACHE --report atlas/reports/main-rivers.json
python3 atlas/research/biome_names.py Ecoregions2017.zip --report atlas/reports/biome-names.json
python3 atlas/research/test_enrichment_tools.py
```

`CACHE` holds the locked Natural Earth archives. `main-rivers.json` lists every river, piece and open end.
