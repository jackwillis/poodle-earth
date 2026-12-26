# Editions, enrichments and a sequence of work

For [#52](https://github.com/jackwillis/poodle-earth/issues/52) and
[#53](https://github.com/jackwillis/poodle-earth/issues/53). A proposal, not a commitment. No source below marked
"new" is approved, and none was downloaded. The licence notes on new sources come from a web search on
2026-12-26. Read the licence itself before adopting one.

## Can one system produce several editions?

The three recipes in `atlas/editions/recipes.json` still build, and their uncompressed layers match the files
from November. They choose layers and detail, but they write research files, not packs a reader can load.

| Edition | State | What is missing |
| --- | --- | --- |
| Compact, embedded | Every shipped artifact rebuilds byte for byte | One command that builds all of it from a recipe |
| Finer coastline and borders | The line format and builder already fit | The builder is pinned to 110m files. Nothing ships them ([#48](https://github.com/jackwillis/poodle-earth/issues/48), [#50](https://github.com/jackwillis/poodle-earth/issues/50)) |
| Finer terrain | The half-degree pack exists and loads by hand | An edition that carries it |
| Larger catalog | The format holds 4,096 places | The 256-name list in the reader. All of Natural Earth's 7,342 places would exceed the format. |
| Separate enrichment packs | Research only | A layer contract ([#31](https://github.com/jackwillis/poodle-earth/issues/31)) |

Measured with the shipped line encoder:

| Layer | Points | Bytes |
| --- | --- | --- |
| Coastline 110m, 50m, 10m | 5,127 / 60,412 / 405,065 | 21,068 / 247,388 / 1,636,752 |
| Borders 110m, 50m, 10m | 2,993 / 19,746 / 75,761 | 13,328 / 80,580 / 334,704 |
| Rivers 50m, rank 2 or less; rank 5 or less | 5,087 / 16,939 | 20,888 / 69,992 |
| Rivers 10m, all | 255,343 | 1,030,472 |

These are file sizes. Memory and drawing cost on the G4 are not measured.

**Identity across editions.** Cities are keyed by Wikidata number, so they keep their identity in any edition.
Countries are known by their row in one pack, and the fact table is tied to that pack's checksum. A second
country pack would therefore need a stable country key first.

## Enrichments

| Enrichment | Source | Licence | Processing and review | Size | What a reader could ask |
| --- | --- | --- | --- | --- | --- |
| Rivers and lakes | Natural Earth 50m, 10m (approved, pinned) | Public domain | Pick ranks without breaking a river into pieces; keep lake centre lines and intermittent rivers apart | 21 KB for the main rivers | Which cities share a river? |
| Biomes and ecoregions | RESOLVE 2017 (approved, pinned) | CC BY 4.0 | Name the biome under the pointer; the shipped grid merges 14 biomes into four. Names in the source are not all UTF-8. | One byte a cell for biomes at one degree (64,800 before compression); 25 KB of names for all ecoregions | Where else is it like this? |
| Seas, ranges, peaks | Natural Earth physical labels (approved publisher, new files) | Public domain | Heavy review: the publisher warns that peaks can be misplaced and heights wrong | Small: names and points | What are these mountains called? |
| Watersheds | HydroBASINS (new) | Unclear: sources state different licences for different versions | Simplify and check shared edges | Not measured | Where does rain here end up? |
| Climate classes | Beck et al. 2023 Köppen-Geiger (new) | Reported CC BY 4.0 | Majority class per cell; say which period | One byte a cell | Which places share this climate? |
| Comparable city populations | GHSL Urban Centre Database R2024A (new) | Reported CC BY 4.0 | Match centres to cities; one definition for all, which is what #153 lacks | A few bytes a city | Is this city really larger than that one? |
| First-level regions | Natural Earth 10m states and provinces (new file) | Public domain | Disputed areas need a policy | Large; not measured | Which province is this? |
| Relationships (capital of, borders, shares a river) | Derived from the above, or Wikidata (approved) | As the source | Each claim reviewed. Shared polygon edges only suggest a border. | Small | How are these two places connected? |
| Comparison plates and journeys | Written by hand over existing places | Project's own | Editorial | Tiny | A guided first visit |

Sources for the licence notes: [Köppen-Geiger paper](https://www.nature.com/articles/s41597-023-02549-6.pdf) and
[dataset](https://figshare.com/articles/dataset/High-resolution_1_km_K_ppen-Geiger_maps_for_1901_2099_based_on_constrained_CMIP6_projections/21789074),
[HydroRIVERS](https://hydrosheds.org/page/hydrorivers) and
[HydroSHEDS v2](https://www.hydrosheds.org/products/hydrosheds-v2),
[GHSL report](https://human-settlement.emergency.copernicus.eu/documents/GHSL_UCDB_R2024.pdf),
[Natural Earth physical labels](https://www.naturalearthdata.com/downloads/110m-physical-vectors/110m-physical-labels/).

**Best first two:** main rivers, because the source is approved, the cost is 21 KB and the atlas has none; and
biome names, because the data is already in hand and it answers a question about any point on land.

## Sequence

Each step is useful alone. Owner decisions are marked.

1. **Reproduction check and city curation file.** Drafted under #53.
2. **Reader:** test visibility before filling the 256-name list, and admit dots by tier (#38). This gives the
   largest visible gain, and it lets the catalog grow.
3. **Owner decision:** are capitals exempt from the one-million floor? Then review the capitals (#151), pin one
   response and add them through the curation file.
4. **Owner decision:** the ranking rule. Fill the existing tier field from it (#153). No format change.
5. **Rivers:** one layer number in the line format (a contract change, #31), then the main 50m rivers.
6. **Stable country keys**, then the 50m country shapes and the small states.
7. **One recipe that builds the compact edition**, once a second edition is ready to share it.
