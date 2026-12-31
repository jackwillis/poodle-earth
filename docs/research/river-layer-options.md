# River layer: format options and a first slice

**Status:** proposal for owner review, 2026-12-26. Nothing here is adopted. Refs #31 (pack format), #53, #52, #48, #50, #72.

Rivers would be the first layer added to the atlas since its line format was written.
[GATL version 1](../atlas-format.md) allows two layers, coastline and border, and its reader refuses any other. So
adding rivers is a contract change. This note keeps to [ADR 0003](../adr/0003-atlas-production-boundary.md) and the
[layered atlas note](cd-rom-atlas-architecture.md), and chooses no container, index or chunk size. The measurements are in
[the river report](../../atlas/reports/main-rivers-2026-12-26.md).

## Four things to keep apart

| | What it is | Where it belongs |
| --- | --- | --- |
| **Identity** | "The Nile", whatever file draws it | The atlas catalog. [ADR 0005](../adr/0005-entity-identity-and-navigation.md), still a draft, wants the project's own IDs, not Wikidata's or a row number |
| **Geometry** | Lines at one level of detail, each a river or a line through a lake | The river file |
| **Presentation** | Color, width, order, the zoom at which rivers appear, names | The reader |
| **Storage** | Embedded, a file beside the application, or a disc | The loader (#48). The bytes are the same in each |

## Options

| | A. Rivers inside `atlas.gatl` | B. A separate river file, same line layout | C. A new river format with a feature table |
| --- | --- | --- | --- |
| **Change** | GATL version 2 allows more layers, and the shipped file becomes version 2 | GATL version 2 allows river and lake-line layers. `atlas.gatl` stays version 1, byte for byte | New magic, new decoder: each river has an ID, a name, a class and its lines |
| **Older reader** | Refuses the whole file, and falls back to its embedded atlas | Refuses only the river file | Refuses only the river file |
| **New reader** | Must read versions 1 and 2 | Must read versions 1 and 2, and hold a second, optional file | A second decoder and its tests |
| **Rivers optional** | No: another file repeats coast and borders | Yes | Yes |
| **Selectable, named rivers** | Not yet | Not yet; option D adds them | Yes, but it fixes how identity is stored while ADR 0005 is a draft |
| **Cost at rank 3, 0.05°** | About 11.7 KB more | About 12 KB with header and credit | About 1 KB more than B, estimated |

**D. B, then a companion table later.** A small file lists each river once: its reviewed ID, name, and range of lines in one
river file, which it names by checksum. The country facts are tied to their pack in the same way, and ADR 0005 asks for such a
binding. Each level of detail has its own companion, and all point to the same IDs. So one river can have several
representations, and replacing a file cannot turn one river into another.

**Rejected:** storing rivers as `border` lines, which would mislabel them and draw them as borders; and generated C++ tables,
which could never be an optional file.

## Recommendation: B now, D when identity is settled

B is the smallest change that keeps every shipped byte and every older reader working.

- **Version 2 is version 1 with two more layer numbers:** 3 for a river, 4 for a line through a lake. The header, table,
  points, limits, checksum and credit text stay the same, and the reserved bytes stay zero.
- **Lines of one river are written next to each other.** This costs nothing and lets a later companion table name a river by a
  first line and a count.
- **No ID, name or rank in the file.** One file is one choice of rivers at one level of detail. More rivers or finer lines are
  another file.
- **Checked:** today's reader reports "unsupported version" for version 2, and "unknown layer" for a layer 3 in version 1.

**Optional files and discs.** The file is opened once, read once from start to end, checked, and never written. That suits a
read-only disc and needs no index. A later container can carry these same bytes as one entry, and regional or finer files
can use the same layout. A file too large to hold at once is the point where #31's index work is needed; at 24 bytes a point
in memory, the full 10m rivers (255,343 points) would take about 6 MB. This proposal does not solve that.

## First slice, if approved

1. **Builder:** a reviewed list of rivers, and a tool that writes `rivers.gatl` from the pinned 50m source. Rank 3 at 0.05° is
   the suggested start: 82 named rivers, about 12 KB.
2. **Reader core:** accept version 2 with its two layers, and draw an optional second line file before the coastline.
3. **X11 only, by an explicit `--rivers FILE`.** Not embedded, not in a release, and off without the option.
4. **Tests:** version 1 bytes and pixels unchanged without the file; damaged, short, and wrong-version river files refused with
   the atlas still shown.

**Left for later, each with its own decision:** Mac OS 9 loading (after #48's first loader, still open as #181, is accepted on the
G4), embedding, names and selection (D), a finer level, and any container.

**It would fail if** drawing on the G4 is too slow in a drag. Host drawing of the moving view took 18 to 19% longer. The G4 cost is
unknown, and rivers could then be left out while the globe moves.

## Decisions for the owner

1. Is B the direction, with version 2 of the line format?
2. Which rivers: rank 3 (no Rhine) or rank 4 (124 rivers, about 16 KB), or rank 3 with a few reviewed additions?
3. Should lines through lakes be drawn like rivers, drawn lighter, or hidden over water? The class allows any of these.
4. May the first slice start, or should it wait for #48's G4 acceptance?
5. Should Natural Earth's 110m rivers be pinned and compared, since they match the coast the atlas draws? This is a new file from an
   approved publisher.
