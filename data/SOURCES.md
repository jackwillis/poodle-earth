# Atlas data provenance

`atlas.gatl` is generated; the format is described in `docs/atlas-format.md`. The same text is
embedded in the file itself.

| Layer | Dataset | Version | Source ZIP SHA-256 |
| --- | --- | --- | --- |
| Coastline | Natural Earth 1:110m coastline | 4.1.0 | `664449b39070027e882abb295974d182afec18ca21107273d17e9e8bf6f64817` |
| Lake shores (in the coastline layer) | Natural Earth 1:50m lakes | 5.0.0 | `f28d42c286d96b57a17aac2cbeb432f8c65532c20063495711fbc64e24666df3` |
| Borders | Natural Earth 1:110m admin-0 boundary lines (land) | 5.1.0 | `bb2954981570498a4b4344f8e83fa54caa5858e15e800094112407d2bd2f940d` |

- Coastline ZIP: https://naturalearth.s3.amazonaws.com/110m_physical/ne_110m_coastline.zip
- Borders ZIP: https://naturalearth.s3.amazonaws.com/110m_cultural/ne_110m_admin_0_boundary_lines_land.zip
- Lakes ZIP: https://naturalearth.s3.amazonaws.com/50m_physical/ne_50m_lakes.zip
- Terms (public domain): https://www.naturalearthdata.com/about/terms-of-use/
- Retrieved 2026-11-01. The hashes match those recorded for the v1 prototype, retrieved the same
  day. The ZIPs are not committed (about 140 KB); the builder verifies them.
- Natural Earth draws de facto boundaries. The border layer is a cartographic reference, not a
  statement about sovereignty.

Regenerate (needs only Python 3's standard library):

```
python3 tools/atlas-builder/build_atlas.py ne_110m_coastline.zip \
    ne_110m_admin_0_boundary_lines_land.zip data/atlas.gatl --lakes ne_50m_lakes.zip
```

The output is byte-identical for the same inputs (SHA-256 of `atlas.gatl` as built on
2027-01-02: `15f9707ea65c95a1afe589fc53d373e80550152126ab504e15f0e423ff1a57bc`; without `--lakes` it
is the file of 2026-11-01, `ec2f5bde911fc131610786520a36482a98ad7312f29b953abc7ba6ccda8df773`).

## Elevation source check — 2026-11-01 (stop before builder)

Selected source for the future coarse pack: NOAA NCEI **ETOPO 2022 v1, 60 arc-second global
Ice Surface elevation**. This includes ocean bathymetry and the top of the Greenland/Antarctic
ice sheets, rather than the bedrock beneath them. The dataset is identified by
[DOI 10.25921/fd45-gt74](https://doi.org/10.25921/fd45-gt74).
The [official product page](https://www.ncei.noaa.gov/products/etopo-global-relief-model)
links the 60-second surface NetCDF below. The
[dataset metadata](https://www.ncei.noaa.gov/metadata/geoportal/rest/metadata/item/gov.noaa.ngdc.mgg.dem%3Aetopo_2022/html)
identifies these NOAA data as public domain in the United States and **CC0-1.0 worldwide**.

| Observed source | Value |
| --- | --- |
| File | `ETOPO_2022_v1_60s_N90W180_surface.nc` |
| Downloaded bytes | **478,290,125** |
| SHA-256, computed from complete download | `74bbc5c23e85188d93f0beba8116babf69e1a8f160e8dc9f053bf8df01b197b6` |
| Format | NetCDF-4 classic model in HDF5; gzip-compressed datasets |
| Elevation | `z(lat, lon)`, float32, **10,800 × 21,600** cells |
| Height reference | Meters, positive up; EGM2008, EPSG:3855 |
| Cell registration | Area/cell registered (`GDAL_AREA_OR_POINT=Area`, `node_offset=1`) |
| No-data value | `-99999.0` |

- [Exact HTTP source](https://www.ngdc.noaa.gov/thredds/fileServer/global/ETOPO2022/60s/60s_surface_elev_netcdf/ETOPO_2022_v1_60s_N90W180_surface.nc)
- [NOAA catalog entry](https://www.ngdc.noaa.gov/thredds/catalog/global/ETOPO2022/60s/60s_surface_elev_netcdf/catalog.html?dataset=globalDatasetScan/ETOPO2022/60s/60s_surface_elev_netcdf/ETOPO_2022_v1_60s_N90W180_surface.nc)

Retrieved 2026-11-01, America/Chicago. HTTP 200, `application/x-netcdf`; Last-Modified
2022-10-04 21:55:19 UTC. The catalog's advertised byte count matched the full download.
The SHA-256 was streamed during download and independently recomputed with `sha256sum`;
this is our observed digest, not a claimed publisher checksum. The source is not committed. It
was moved on 2026-11-01 from `/tmp` to `<verified-source-cache>` on the development laptop
so a reboot does not lose it; any copy of the file is valid if its SHA-256 matches the digest in
the table above (re-verified after the move).

Inspection of the actual file with h5py confirmed HDF5 magic `89 48 44 46 0d 0a 1a 0a`,
`_nc3_strict=1`, CF-1.5, the shape/type/units above, and coordinate arrays. Longitude increases
from -179.99166666666667 to 179.99166666666667 degrees; latitude increases from
-89.99166666666666 to 89.99166666666667 degrees. **Row zero of `z` is south**, even though the
stored GDAL GeoTransform describes a north-origin raster. A future builder must follow the
coordinate variables rather than assume north-to-south row order. Corner samples were read
successfully (southwest 2832.339599609375 m, northwest -4153.25 m); the whole elevation array
was not scanned for extrema or missing values.

The THREDDS catalog contains an apparently stale ETOPO1 description/citation. Source identity
here follows the ETOPO 2022 product link, exact filename and dataset metadata, not that catalog
summary. Attribution for a future generated pack should cite NOAA NCEI, the DOI above and its
access date. No GELV format, decoder, builder, quantization table or elevation pack was created
in this source-check pass.

## Generated elevation pack — 2026-11-01

The subsequent all-open-items pass implemented GELV v1 and built `elevation-1deg.gelv` from the
verified persisted source above. The source SHA-256 was rechecked before conversion. The pack is
360x180, 65,352 bytes, SHA-256
`2ceb255dcdad98fe28beaf85f1a64122956af4a8388e95f094858d3162b085be`.
Two independent conversions produced identical bytes; a later equivalent scalar quantizer
reproduced the same digest. Build environment: h5py 3.16.0, numpy 2.5.4, modern host Python.
The data retains the source's CC0-1.0 status; conversion tools and runtime code are GPL-3.0-or-later.
See `docs/elevation-format.md` for the mean-cell aggregation and quantization table decisions.

## Country polygons (verified 2026-11-01)

Natural Earth 1:110m Admin 0 Countries, version 5.1.1; 177 source records. Product page:
https://www.naturalearthdata.com/downloads/110m-cultural-vectors/110m-admin-0-countries/
Terms: https://www.naturalearthdata.com/about/terms-of-use/ (public domain).
Exact ZIP: https://naturalearth.s3.amazonaws.com/110m_cultural/ne_110m_admin_0_countries.zip
Actual bytes 214,976, SHA-256 `0f243aeac8ac6cf26f0417285b0bd33ac47f1b5bdb719fd3e0df37d03ea37110`.
ZIP inspected: ESRI Polygon shapefile, UTF-8 DBF, VERSION.txt 5.1.1. Source is outside repo.
Builder preserves multipart exteriors and holes, normalizes spherical orientation, quantizes to
microdegrees and transliterates English ADMIN labels to ASCII for classic font portability.
Two Russian source longitudes 180.00000000000006 are clamped within a 1e-9-degree source tolerance.
The builder reads reviewed display names from `country-names.json`: Tanzania is shown for the source record
United Republic of Tanzania. An entry that does not match its record stops the build. So does a repeated key,
here or in `country-facts-review.json`.
Generated `countries.gpol`: 91,909 bytes, SHA-256
`7d10431c0a820023c11bfecf5812c32f38fbdafdf8108bd60e2b854efc1e4157`.
The source's generalized de facto boundaries and labels are cartographic conventions; small islands
and some countries are absent at this scale. Made with Natural Earth.

Country card facts (2026-12-14, #137): `src/data/country_facts.inc` is generated from the same ZIP and
`data/country-facts-review.json`, which lists the reviewed rows; the owner's merge approves them.
Only `SUBREGION` is used, shown as the card's region: Natural Earth's world region for the whole
record, which the ZIP's README says "roughly follows the United Nations setup". Each reviewed row's
`ADMIN`, `NE_ID` and `WIKIDATAID` must equal DBF record *i*, and the table is stamped with the GPOL
CRC; a pack with another CRC or row count shows no facts. Regenerate (writes the pack too):

```
python3 tools/country-builder/build_countries.py ne_110m_admin_0_countries.zip data/countries.gpol \
  --facts data/country-facts-review.json src/data/country_facts.inc
```

Country names on the map (2026-12-28, #342): `src/data/country_map_names.inc` is generated from the same
ZIP and `data/country-map-names.json`. Each entry gives a country's ordinary name for the map and the
shorter names to try when it does not fit, each with the Natural Earth field or the issue it comes from.
The build stops when an entry does not match its record, when a name differs from its named field, or
when a name also occurs in another country's names and the entry does not say why it may be used.
Formal names and search aliases are recorded there for review and are not in the app. Add
`--map-names data/country-map-names.json src/data/country_map_names.inc` to the command above.

## City starter snapshot (retrieved 2026-11-01)

Wikidata Query Service: https://query.wikidata.org/sparql ; exact query in
`tools/places-builder/cities.sparql`. Structured data is CC0:
https://www.wikidata.org/wiki/Wikidata:Licensing . Only entity labels, Q identifiers and coordinates
are used; no surrounding wiki prose. Exact response retained in `wikidata-cities-20261101.json`:
8,246 bytes, SHA-256 `cbd362a13849bbd00b78d43c29937a383e79796524f87d754f2b8e179cc3c9da`.
The response has 20 entities; inspection found Q3139 is Alpes-Maritimes, not a city, so the builder
explicitly excludes it. The resulting 19-place starter pack `cities.gplc` is 613 bytes, SHA-256
`6dec1b1d5251ca86a3e353147b2cc6e553d7e8d24df02181beb9581f7afc06e4`.
A second request for a corrected query received HTTP 429; the original successful response and its
original query are retained and pinned, with the exclusion expressed in the builder. The app does
not contact Wikidata. This is neither a complete gazetteer nor a ranking, and coordinates may change.

## Glaciated-areas source check — 2026-11-01 (not yet used by any builder)

Candidate source for an ice flag in the elevation pack (Antarctica and Greenland white, coastal
rock not): Natural Earth **glaciated areas** polygons, physical theme, version **4.1.0** at all
three detail levels. Public domain (same terms as the other Natural Earth layers). Nothing reads
these files yet; they are recorded so the later builder can verify them.

| Level | ZIP bytes | Source ZIP SHA-256 | Records | Parts | Points |
| --- | --- | --- | --- | --- | --- |
| 1:110m | 19,590 | `7247fc9dc9b7d66b0bd8970fad81c46cb18d392ed52be348a313bbd8c1f4b990` | 11 | 12 | 827 |
| 1:50m | 216,484 | `f48644b4523482501bcd380c4b7345ba574ab79b87df753447d772ea239b7daf` | 377 | 395 | 18,868 |
| 1:10m | 1,644,604 | `de6ff396ab7eee8cbe2146030cc29278ef67c468e5675c748b1372e241ecbbff` | 1,886 | 2,558 | 239,371 |

- URLs: `https://naturalearth.s3.amazonaws.com/{110m,50m,10m}_physical/ne_{110m,50m,10m}_glaciated_areas.zip`
- Counts come from reading the `.shp` headers and records (shape type 5, polygon); byte counts and
  hashes are from the complete downloads. Not measured: how the polygons rasterize onto the 1-degree grid.
- Antarctica is the largest polygon at every level (bounding box to -90 latitude, north edge -63);
  Greenland is the second (about 60 to 83 N). At 110m the layer is only 11 records, so it
  covers the two ice sheets and a few caps; 50m adds many smaller glaciers. 50m at about 217 KB
  is small enough to use as a build-time input; it never ships to the target.
- The ZIPs are not committed. They are kept at `<verified-source-cache>` on the
  development laptop.

## Lakes source check — 2026-11-01; builder adoption 2026-11-02

Candidate source for water cells in the elevation pack (the Great Lakes are missing from the 110m
coastline and are one cell or less at 1 degree): Natural Earth **lakes** polygons, physical theme,
version **5.0.0** at all three detail levels. Public domain (same Natural Earth terms as the other
layers). The elevation builder now reads the pinned 50m file when `--lakes` is supplied.

| Level | ZIP bytes | Source ZIP SHA-256 | Records | Parts | Points |
| --- | --- | --- | --- | --- | --- |
| 1:110m | 23,622 | `f2eed3c738a93010770acb0ba44273ea6a83b053641588bc902d9d6fd1cdafcb` | 24 | 24 | 465 |
| 1:50m | 252,615 | `f28d42c286d96b57a17aac2cbeb432f8c65532c20063495711fbc64e24666df3` | 412 | 465 | 19,778 |
| 1:10m | 2,349,685 | `0803a06f9c3cb4671d89b68c48b142aad9366ba40f665245e12a913fbc61722a` | 1,355 | 1,597 | 162,852 |

- URLs: `https://naturalearth.s3.amazonaws.com/{110m,50m,10m}_physical/ne_{110m,50m,10m}_lakes.zip`
- Measured from the complete downloads: byte counts, SHA-256, shape type 5 (polygon) at every level,
  and record, part and point counts read from the `.shp`. Names come from the `.dbf` `name` field.
- The five Great Lakes are present at every level, one record each (a part is a ring; islands are
  holes, so use even-odd fill). Bounding boxes agree to about 0.1 degree across levels. Points per
  lake at 50m: Superior 446, Michigan 313, Huron 583, Erie 172, Ontario 229 (110m: 31, 32, 32, 19,
  17; 10m: 1311, 785, 1540, 404, 548). Lake Victoria and Lake Baikal are also present at every level.
  **No record named Caspian exists** at any level; the Caspian Sea is not in this layer.
- **Rasterization estimate (measured, one-off Python, not a builder):** the five Great Lakes at 50m
  against 1-degree cells with edges on whole degrees, sampling 16 x 16 points per cell and filling by
  even-odd. 67 cells touch a Great Lake polygon. **29 cells are more than 50% water** by lon/lat
  area (not cos-latitude weighted); 30 cells have their center inside a polygon. The two rules
  disagree on 5 cells (lon/lat of the cell's west-south corner: -89/48, -88/44, -80/42, -80/43,
  -77/43), so the choice of rule changes the picture slightly. Largest cells are nearly all water:
  Superior at -87/47 is 100%, -88/47 is 98%, -89/47 is 95%.
- Not measured: how lakes beyond the Great Lakes rasterize, the effect on the other lakes at 1
  degree, whether the elevation file already shows the Great Lakes as water, and any builder cost.
- The ZIPs are not committed; they are kept at `<verified-source-cache>` on the
  development laptop. 50m (about 253 KB) is the likely build-time input; it never ships to the target.

GL-28 re-verification, 2026-11-02: persisted 50m ZIP SHA-256 recomputed and matches the table;
VERSION.txt inspected as 5.0.0 and all 412 polygon/DBF records read. The bundled one-degree pack
now uses cell-center even-odd water marking, preserving island holes and antimeridian wrapping.
135 centers selected globally, 132 nonnegative cells changed to the v1 shallow-water color proxy;
30 Great Lakes centers, 29 changed. Both complete source conversions agree: 65,352 bytes,
SHA-256 `8d0fd2e6777f24dc13ac47e0f73aa459e503c70116d66a61bb2b339b618766a6`.
The previous `2ceb255d...` pack is the historical ETOPO-only build. Source ZIPs remain outside Git.
See docs/elevation-format.md for the explicit loss of positive inland-water elevation in v1.

## World cities pack (retrieved 2026-11-02)

Wikidata Query Service (`https://query.wikidata.org/sparql`), structured data under CC0
(https://www.wikidata.org/wiki/Wikidata:Licensing). Only Q identifiers, English labels, coordinates,
population and country identifiers are used; no wiki prose. Exact query:
`tools/places-builder/cities-large.sparql`. One request, HTTP 200, no retry needed; response retained
unmodified as `data/wikidata-cities-large-20261102.json`: 352,844 bytes, SHA-256
`88958f1d3f969c3d2423f299e2c460b397ff1af7dd3c61273d0a3098d569b98f`, 534 rows. The query uses
`SAMPLE()` for coordinates and country, so re-running may differ; the retained response is the pin.

Selection (in the builder, not the query): population at least 1,000,000, at most 30 cities per
country by population (cap chosen because China has 252 of the 534 rows; with the cap the pack has
304 cities in 94 countries). Generated `data/cities.gplc`: 9,641 bytes, SHA-256
`89b154930fa6017cf31c765f038dbcb8fdfd8e66ffadbfc16356c0dcebc95089` (v1; regenerated 2026-11-19 as GPLC v2 with a population tier per city, same 9,641 bytes, SHA-256 `2cd7ce0828794e858e941b526ceabb30333628579cec857592f9bfdab7ee322d`, tier floors 10M, 5M and 2.5M; regenerated 2026-12-06 without the duplicate items Q7473516 Tokyo and Q23696223 Cali, which the snapshot returns alongside Q1490 and Q51103 for the same settlements: 302 cities in 94 countries, tiers 27, 42, 43 and 190, 9,584 bytes, SHA-256 `a0e3f0c337e3447159ea89509888b59341854f9f5ef507ed979299560309f03f`; regenerated 2026-12-14 with one reviewed display name, Q116170766 "Madrid city" shown as Madrid, same item, coordinates and tier: 302 cities, 9,579 bytes, SHA-256 `12c27045452de47e2c21df98b2869052cc94ae07404c7e11d6c7aba588162fc9`), replacing the 19-city starter
(613 bytes, SHA-256 `6dec1b1d5251ca86a3e353147b2cc6e553d7e8d24df02181beb9581f7afc06e4`, kept as
`tests/data/cities-starter19.gplc`). Regenerate:

```
python3 tools/places-builder/build_places.py --large data/wikidata-cities-large-20261102.json data/cities.gplc
```

Not verified: Wikidata population and coordinates are community data and may be wrong or outdated for
individual cities; no city was checked by hand beyond the label transliteration. Population is each
item's largest statement, so figures mix definitions. Not a complete gazetteer and not a ranking.

## Reviewed city additions (retrieved 2026-12-06)

Wikidata Query Service (`https://query.wikidata.org/sparql`), structured data under CC0, as above.
Exact query: `tools/places-builder/cities-include.sparql`, the projection and aggregation of
`cities-large.sparql` with the items listed explicitly. Purpose: replace the large response's Q56037
East Berlin (dissolved 1990-10-02; 1989 population; country the German Democratic Republic) with Q64
Berlin, a different entity, rather than relabelling the historical record. One POST request, HTTP 200,
no retry; response retained unmodified as `data/wikidata-cities-include-20261206.json`: 786 bytes,
SHA-256 `b654153da4582deaf125b8d3c3c78ef51eb8e8dc5f7371a2a2d98e61a450f663`, 1 row (Q64, "Berlin",
`Point(13.383333333 52.516666666)`, population 3,700,577, country Q183). Regenerated
`data/cities.gplc` (2026-12-14, with the Tokyo and Cali exclusions and the Madrid display name):
302 cities, tiers 27, 42, 44 and 189, 9,574 bytes, SHA-256
`beda7b6ad31d5f3c6a851b1f14c472f27e24b6484fb7f9eb81b9dab0d7d2d475`. The same caveats apply: the
population is the item's largest best-rank statement, and `SAMPLE()` makes re-running the query
non-reproducible; the retained response is the pin.

## Reviewed large cities (retrieved 2026-12-25)

Wikidata Query Service (`https://query.wikidata.org/sparql`), structured data under CC0, as above.
Twenty-one large cities that the selection above misses, approved by the owner as a list on 2026-12-25
(#429). Most have a Wikidata class that the large query's filter does not return. Q8646 Hong Kong is in
that response, but past the cap of 30 per country (its country there is Q148).

| Retained response, unmodified | Query in `tools/places-builder/` | Bytes | Rows | SHA-256 |
| --- | --- | --- | --- | --- |
| `data/wikidata-cities-reviewed-20261225.json` | `cities-reviewed.sparql` | 14,009 | 21 | `787539c5220ab53d2eff7ec47633b9770c035077962ee3193305c363b289cdb5` |
| `data/wikidata-cities-reviewed-identity-20261225.json` | `cities-reviewed-identity.sparql` | 21,055 | 22 | `85b0b2a59ab438593fde233fb0784516fc937733e01e9ce4ca54c6365c5e16eb` |

One POST request each, HTTP 200, no retry. The builder reads only the first. The second is review
evidence: each item's description, classes, country, and best-rank population statements with their
year. Montreal has two. `tests/test_place_builder.py` checks that the two agree.

The additions pass the one-million floor and are added after the selection, outside the cap, so all 302
earlier cities stay. Generated `data/cities.gplc`: 323 cities, tiers 31, 47, 49 and 196, 10,234 bytes,
SHA-256 `d84f46a4a1b53daa30fa1f4cbe96fbeed12f3c552cd491c18946a43622cd13ed`. The command is the one above.

**Classes from Natural Earth (2026-12-27, #38).** The same 323 cities, now with Natural Earth's own ranking as
the size class instead of population tiers: 26, 42, 69 and 186 cities, 10,234 bytes, SHA-256
`532db28b161e0889557f03e31b050c5551e140725ca7825503e50b22cfbd20a1`. The rank is `MIN_ZOOM` in Natural Earth 1:10m
populated places 5.1.2 (public domain; https://naturalearth.s3.amazonaws.com/10m_cultural/ne_10m_populated_places.zip,
2,811,199 bytes, SHA-256 `cd149186f03d2603e0410da399b980a4357d0ac32d3a2305a49ed3dffcc41d7b`). It is copied to
`data/city-classes.json` by `python3 tools/places-builder/rank_cities.py ne_10m_populated_places.zip`, and the
city builder reads that file, so building the pack needs no archive. Names, coordinates and the choice of
cities still come from Wikidata only. Thirteen cities have no confident match and go in the last class.
One city takes another place's rank (owner, 2027-01-02): Natural Earth lists New Delhi (`MIN_ZOOM` 2.1) apart from
Delhi (4.0), and the atlas shows only Delhi, so Delhi takes New Delhi's. That is `rank_as` in `data/city-curation.json`;
`city-classes.json` keeps Delhi's own rank.

**Population is used only for the one-million floor and the limit per country, and is not in the pack or on any card.** The figures
are not comparable with each other:

- **Reference years run from 2011 to 2026:** 2011 Kolkata; 2015 Ulaanbaatar (the statement Wikidata
  prefers; an ordinary-rank one for 2019 is larger, in the same tier); 2016 Delhi and Tehran; 2017 Dhaka;
  2020 Kinshasa and Los Angeles; 2021 Hong Kong and Osaka; 2022 Buenos Aires, Kyiv, Mecca and Riyadh; 2023
  Montevideo; 2024 Addis Ababa, Chennai, Jakarta and Montreal; 2025 Paris and Vienna; 2026 Budapest.
- **Areas differ.** Some items are a municipality, as Paris is. Others are first-level divisions that
  hold more than the built-up city or less than its metropolitan area: Delhi (a union territory),
  Jakarta and Kinshasa (provinces), Vienna (a state), Hong Kong (a special administrative region).

The pack and the cards name no country for a city, so the additions make no administrative claim. Left
out: Hyderabad in India (Q1361) would repeat the shipped name of Hyderabad in Pakistan. Amsterdam and
San Francisco are under the floor.

## National capitals (retrieved 2027-01-02)

Wikidata Query Service, structured data under CC0, as above. The 61 ordinary capitals in the review of 2026-12-26
(#452), approved by the owner on 2027-01-02 on the condition of a check against a second source (#151).

| Retained response, unmodified | Query in `tools/places-builder/` | Bytes | Rows | SHA-256 |
| --- | --- | --- | --- | --- |
| `data/wikidata-capitals-20270102.json` | `capitals.sparql` | 40,453 | 61 | `f1582e3d3be58f7702be9072b449d4c4cf9c43ff2e672c1bb5abd3ea1ef0d472` |
| `data/wikidata-capitals-identity-20270102.json` | `capitals-identity.sparql` | 46,947 | 62 | `0c4438cfd7ebd4104b7579fb902146fe24bac52e171d0c595b245222597f3cc3` |

**The check.** The list came from the capital flags of Natural Earth. The second response asks Wikidata which country
names each item as its capital now. All 61 are confirmed: one country each, and no second capital (Greece names Athens in two statements). Managua is confirmed
through Q131546626, the city, which Wikidata separates from Q3274, the municipality; the atlas uses Q3274, which has the
population. The two sources place each capital within 5 km of each other. They are not fully independent: Natural
Earth gives the Wikidata item that joins them.

59 of the 61 are under one million, so they skip the floor. Like the large cities above they are outside the
cap and displace none. Each takes its class from Natural Earth: 1, 3, 12 and 45. San José is shown as San Jose, as is the
city in California; Find tells them apart by their coordinates. Generated `data/cities.gplc`: 384 cities, tiers 27, 45, 81
and 231, 12,192 bytes, SHA-256 `1f2fd3df07bb1b77f12e05b7ca16d148178a0c245e4a562f431d0f5a10b28fed`. The command is the one above.

The other 15 proposed places, in 13 countries with a special case, are not added. They include Amsterdam and The Hague.

## Reviewed decisions about single cities (2026-12-26)

`data/city-curation.json` lists every exclusion, display name and addition described in the sections above,
27 entries then and 88 since the capitals, each with its reason, where it was decided, and the label and country that the retained response
gives. They were constants in the builder before; the pack is unchanged, byte for byte. The population
floor, the limit per country and the cuts between classes are rules, not decisions about one city, and stay
in the builder. An entry is not a source: the retained responses remain the only origin of names, coordinates and
populations, except for the shown name of a renamed city.

A change to this file or to a pack should show its geographic effect in words, not only as a binary
difference. `python3 tools/geographic_delta.py OLD` compares the working tree with a Git revision and lists
the cities added, removed, renamed, moved or given another size class, the countries renamed or redrawn, and
the entries that changed, each with its reason. A city that changed without an entry is marked. For work that
should not touch the map, `--expect-none` fails if anything on it differs. The country it gives for a city is
the mapped outline that contains the point, by the same rule as a click in the atlas. It is not a statement of
who governs the city.

An exclusion must take out a city that the rules would otherwise select, with every other entry in force.

## GL-34 land classes — source check, 2026-11-02

Chosen: **RESOLVE Ecoregions 2017**, Dinerstein et al. (2017), *An Ecoregion-Based Approach to
Protecting Half the Terrestrial Realm*, BioScience 67(6), 534–545,
https://doi.org/10.1093/biosci/bix014 . Official source/download/license page:
https://ecoregions.world/ ; archive https://storage.googleapis.com/teow2016/Ecoregions2017.zip .
The official page explicitly licenses the shapefile under **CC BY 4.0**; every one of its 847
DBF records independently says `CC-BY 4.0`. License: https://creativecommons.org/licenses/by/4.0/ .
This permits commercial redistribution and adaptation with attribution, license link and a change
notice, including distribution with GPL-3.0 software. The derived dataset retains CC BY 4.0;
this does not relicense the upstream data as public domain or change the code's GPL license.
No noncommercial/share-alike condition or software restriction is added. See LANDCLASS-NOTICE.txt.

Downloaded archive: **149,248,653 bytes**, SHA-256
`be36d6209e443038d02e309f0447c6e7f2a62f5fe60c605ffe90d064952f2a60`.
Stored outside Git at `<temporary-test-binary>/Ecoregions2017.zip` (ephemeral; retain separately
for later reproduction). Members: SHP 243,042,148 bytes, DBF 1,027,078, SHX 6,876, PRJ 257.
PRJ is WGS84 / EPSG:4326 geographic longitude/latitude. DBF has 847 records: 846 named ecoregions
plus one N/A rock/ice record, 14 numbered biomes. All license fields checked before builder work.
The archive contains no separate license file; preserve the official license page and DBF evidence.
Exact explicitly supplied download header: `User-Agent: globe-builder/0.1 (offline data build tool)`.
No email/contact details, authentication or cookies were supplied.

This is a **biome regionalization, not a contemporary land-cover survey**: potential forest biomes
can include cultivated/urban land, and biome boundaries have their own resolution/uncertainty.
At one degree small features disappear. It is preferable here to guessing deserts from latitude
or deriving semantic classes from shaded RGB imagery. Natural Earth raster terms were also checked
(public domain) but those display images are not a categorical biome grid. Original WWF data was
not substituted for the specifically licensed RESOLVE 2017 archive. Greenland ice remains outside
this assignment (GL-40); N/A is unknown, not an ice flag.

Builder adoption in this pass: two full 1-degree conversions reproduce **3,607 bytes**, SHA-256
`52f39e0b1623ccde92462c591da8335649064ff3d6e892b671cf02f3519070cc`; 64,800 decoded class bytes.
Center/even-odd sampling, simplified biome mapping, no nearest-neighbor gap filling; see
[typed resource contract and limitations](../docs/landclasses-format.md). No GELV or glacier data
changed. Archive roundoff repair is bounded to 1e-9 degrees; all other out-of-range coordinates
are rejected. The shipped data credit is `LANDCLASS-NOTICE.txt`, not the software GPL notice.

## Half-degree elevation — 2026-11-05

`elevation-0.5deg.gelv` uses the same pinned ETOPO 2022 60s ice-surface source and pinned Natural Earth 50m lakes input as the current one-degree pack. Two complete conversions reproduced 720 x 360 cells, 259,752 bytes, SHA-256 `b51499b5c0a4dc09dd5ac62d27b6a520033b2411c858b71728e5e5df0f5e7906`. No new source download. Same CC0 ETOPO and public-domain Natural Earth provenance above. Build with the existing elevation builder, `--cell-degrees 0.5 --lakes ne_50m_lakes.zip`. The full X11 edition embeds both levels by default; the OS 9 floppy keeps one degree. Explicit X11 imports retain the original coarse base plus user-supplied packs instead of the optional built-in half-degree pack.

2026-12-14 (#368): the X11 edition no longer embeds this pack; like the OS 9 edition it ships the one-degree level alone. The file stays in `data/` unchanged and loads with `--elevation data/elevation-0.5deg.gelv`.
