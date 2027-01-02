# GPLC v1 and v2 places

All integers little-endian. The 24-byte header contains magic GPLC, uint16 version 1 or 2 and flags 0,
uint32 count (1..4096), text bytes (1..1048576), reserved 0 and CRC at byte 20. CRC covers bytes
0..19 then 24..EOF. Exact size: 24 + 24*count + text bytes.

Each 24-byte record contains uint32 Wikidata Q number, int32 longitude and latitude in microdegrees,
uint32 name offset, name length and a final uint32. In v1 that last field is reserved 0. In v2 it is the
tier, a display rank 0..3 (0 first): which cities to mark and name at which zoom. It is not a population. A
reader reports tier 3 for every v1 place. In the bundled pack it comes from Natural Earth's `MIN_ZOOM`
(`data/city-classes.json`): up to 2.7 is tier 0, 3.7 tier 1, 4.0 tier 2, and later or unmatched is tier 3. Q numbers are positive and strictly increasing.
Coordinates are within +/-180 / +/-90 degrees. Names partition the text table contiguously;
each is 1..95 printable ASCII bytes, without a terminator. Labels are transliterated for classic
fonts. Decoder validation is bounded, zero-copy and allocation-free.

The bundled pack is v2 and contains 384 world cities (12,192 bytes; tiers 0 to 3 hold 27, 45, 81 and 231; the cap is 4,096 places). 302 come
from the selection rule 21 are reviewed large cities and 61 are national capitals. Selection rule: Wikidata instances of city or big city with coordinates, an English label and a largest population
statement of at least 1,000,000, at most 30 per country (by population, ties by lower Q number) so that
China's 252 qualifying prefecture-level cities do not supply half the pack. Population itself is not stored
in the pack, and does not choose the tier: definitions differ between city proper, prefecture and urban area.
The retained response (`data/wikidata-cities-large-20261102.json`) and exact query
(`tools/places-builder/cities-large.sparql`) are pinned; the builder checks the response hash. Reviewed
decisions about single cities are in `data/city-curation.json`. The builder skips
the inspected Q3139 (Alpes-Maritimes, a department) and Q56037 (East Berlin, dissolved 1990), merges the reviewed additions in the retained include response (`data/wikidata-cities-include-20261206.json`, query `tools/places-builder/cities-include.sparql`: Q64 Berlin) under the same floor and cap, shows the reviewed display names in place of a record's English label (Q116170766 "Madrid city" is shown as Madrid; the item is unchanged) and transliterates labels to ASCII, failing on any
character it cannot map. The reviewed additions
(`data/wikidata-cities-reviewed-20261225.json`, query `tools/places-builder/cities-reviewed.sparql`) are large
cities the rule misses, such as Paris and Delhi. They pass the same floor but not the per-country cap, so
they displace none of the 302; the builder refuses one that is dropped, already selected or repeats a name.
The capitals (`data/wikidata-capitals-20270102.json`, query `tools/places-builder/capitals.sparql`, #151) are added
the same way but need no population. San Jose in Costa Rica repeats a name; its entry says so (`shares_name`).
Every entry in the curation file states the label and country its response gives. The build stops if that no
longer matches, if the item is missing, or if the entry has no effect on the pack. The earlier 19-city starter is kept as a test fixture
(`tests/data/cities-starter19.gplc`). Multiple coordinates for one Q number are resolved
deterministically by tuple order. See data/SOURCES.md for license, retrieval and hashes.

Unit vectors are cached once. Settled X11 bands draw a small white square with a black outline.
A city is drawn only when its tier suits the zoom, by the rule its name follows (`max_place_tier`), and the
selected city always is; a pack without tiers shows every place. Hidden cities do not answer clicks.
Click within six pixels to identify the nearest visible city; ties choose the lower Q number.
Country selection is the fallback. Both use the same scrolling information window. Moving views
stay outlines only; the benchmark's terrain pins exclude this optional decoration.

Tests cover front/back selection and markers, bounds, malformed/repaired-CRC records, truncations,
every-byte corruption and Python/C++ fixture agreement. Backface-picking, backface-drawing and
non-strict-Q-order mutants fail. GCC sanitizer and clang suites pass 28/28; G4 unit test prints ok.
Retro68 PowerPC and 68k compile checks pass. X11 layout was inspected on a private virtual display;
real display behavior and OS 9 execution remain owner acceptance.
