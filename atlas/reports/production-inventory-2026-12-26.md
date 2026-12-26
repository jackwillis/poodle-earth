# Atlas production inventory and reproduction, 2026-12-26

For [#53](https://github.com/jackwillis/poodle-earth/issues/53), at `main` `fa5821a`. This describes what
exists. It changes no pack.

**Result: all nine shipped geographic artifacts rebuild byte for byte from their pinned inputs.**

## Source to artifact

| Pinned source | Builder | Artifact | Rebuilt |
| --- | --- | --- | --- |
| Natural Earth 110m coastline 4.1.0, land borders 5.1.0 | `tools/atlas-builder/build_atlas.py` | `data/atlas.gatl`, 35,068 bytes | identical |
| Natural Earth 110m countries 5.1.1 | `tools/country-builder/build_countries.py` | `data/countries.gpol`, 91,909 bytes | identical |
| The same file | the same run, `--labels` | `src/data/country_anchors.inc` | identical |
| The same file and `data/country-facts-review.json` | the same run, `--facts` | `src/data/country_facts.inc` | identical |
| Three retained Wikidata responses in `data/` (2026-11-02, 2026-12-06, 2026-12-25) | `tools/places-builder/build_places.py --large` | `data/cities.gplc`, 10,234 bytes | identical |
| Retained Wikidata response of 2026-11-01 | `tools/places-builder/build_places.py` | `tests/data/cities-starter19.gplc` (a test fixture) | identical |
| RESOLVE Ecoregions 2017 | `tools/landclass-builder/build_landclasses.py` | `data/landclasses-1deg.ggrd`, 3,607 bytes | identical |
| NOAA ETOPO 2022 60 arc-second surface, Natural Earth 50m lakes 5.0.0 | `tools/elevation-builder/build_elevation.py` | `data/elevation-1deg.gelv`, 65,352 bytes | identical |
| The same two files | the same builder, `--cell-degrees 0.5` | `data/elevation-0.5deg.gelv`, 259,752 bytes (in `data/`, in no edition) | identical |

Source hashes, exact commands, output hashes and tool versions are in
[pack-reproduction.json](pack-reproduction.json). No artifact was different, failed or lacked an input, so
no case of "equivalent but not identical" arose.

- **Command:** `atlas/research/reproduce_packs.py` (see the [README](../README.md#rebuild-the-shipped-packs)).
- **Environment:** Linux x86-64, CPython 3.14.11, zlib 1.2.13, and the h5py 3.16.0 and NumPy 2.5.4 wheels in
  `requirements-research.lock.txt`, in a container with no network. About three minutes, nearly all of it ETOPO.
- **Second toolchain:** the seven artifacts that need only the standard library are also identical under
  CPython 3.15.3 with zlib-ng. The elevation packs were not tried there.
- **Independence:** this shows the builders are deterministic and the inputs are the recorded ones. It does
  not show the geography is right.

## Gaps found

| Gap | State |
| --- | --- |
| The RESOLVE archive had been kept only in temporary storage and was gone. | Downloaded again from the recorded URL. 149,248,653 bytes, and the hash matched. If the publisher had changed the file, the land classes could not have been rebuilt. |
| ETOPO and RESOLVE are not in `atlas/sources.lock.json`; their pins are in the builders and `data/SOURCES.md`. `sources.py` fetches Natural Earth only. | Open. `reproduce_packs.py` reads the pins from the builders, so there is no second list. |
| `test_audit.py` had failed since the packs changed in December. It compares the packs with a November snapshot, and no CI job ran the `atlas/research` tests. | Fixed here: snapshot regenerated, nine standard-library tests added to CTest. |
| `editions.json` and `places.json` still describe the 304-city pack. | Left as November evidence. Rerunning `audit.py` changes only the figures that come from the city and country packs. |
| City names come from a list of at most 256 candidates, filled in Q-number order before anything tests visibility (`select_place_labels`, `src/render/places.cpp`). Tiers 2 and 3 go through it together at close zoom and are now 245. | Open, runtime. Twelve more cities in those tiers would silently lose the names with the highest Q numbers, wherever the globe is turned. Fix before a larger catalog. |
| `test_geometry_qa.py` needs Shapely, so CTest does not run it. | Open. |

The three experimental editions also reproduce. All their uncompressed layers match the files kept from
November. The gzip copies match only when the zlib is the same: zlib 1.2.13 and zlib-ng compress differently.
Compare the uncompressed layers.

## Where the editorial decisions are

| Decision | Written in | Checked against the source? |
| --- | --- | --- |
| Which city classes and population floor to ask for | `cities-large.sparql` | The retained response is the pin |
| At most 30 cities per country, one-million floor, size tiers | Python constants in the city builder | Not applicable |
| Four city exclusions, one display name, one replacement, 21 additions | Python constants, comments and the test in the city builder; reasons partly in `data/SOURCES.md` | The display name checks the source label. An exclusion that matches nothing is silent. |
| Country display name (Tanzania) | Python constant in the country builder | No. If the source name changed, the override would stop applying without an error. The pinned hash prevents that today. |
| Country facts shown on cards | `data/country-facts-review.json` | Yes: name, Natural Earth ID, Wikidata ID, row and pack CRC |
| Country label position | Natural Earth `LABEL_X`/`LABEL_Y`, or a sampled interior point when that is not on land (Antarctica, Equatorial Guinea, New Zealand, Trinidad and Tobago) | Recomputed on each build |
| Biome groups; the lowest ecoregion ID wins an overlap | Python in the land-class builder | An unknown biome is an error |
| Height colour steps; lakes drawn as shallow water | Python in the elevation builder | Not applicable |
| Which city names appear at which zoom | `max_place_tier` in `src/render/places.cpp` | Runtime policy, not production |

`data/country-facts-review.json` is the pattern to copy: a small file, each row tied to the source record it
was reviewed against, and an error when the two disagree.

## Implemented, experimental, proposed

- **Implemented:** the five builders above, their pins, and strict decoders on the reader's side.
- **Experimental, in `atlas/`:** edition recipes, the identity catalog (every geographic claim in it is
  unreviewed), evidence-bound review decisions, and settlement selection research. None feeds a shipped pack.
- **Proposed only:** stable project entity IDs in packs, Who's On First links, name variants
  ([#342](https://github.com/jackwillis/poodle-earth/issues/342)), and a pack manifest.
