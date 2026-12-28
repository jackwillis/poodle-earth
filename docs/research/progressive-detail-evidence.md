# Optional detail from a slow volume: what is known, December 2026

**Status:** research for #72, #48 and #31. It adopts no format, loader, cache or edition. It takes
stock of the evidence behind [layered atlas and CD-ROM storage](cd-rom-atlas-architecture.md) and
adds one small model of read patterns. Code references are to `main` at `7c6c8a2`.

## Summary

- One external file has been loaded in an experiment, at startup, as a replacement for the embedded
  outlines (#181). Nothing loads detail while the program runs, and nothing has been timed from a CD.
- For elevation, tiles are not needed until the cells are finer than a quarter degree. Coarser
  layers are small enough to read whole.
- The first limit is memory for drawing, not the disc. A quarter-degree grid would need 57 MB of
  terrain workspace. The guard is 32 MiB and the Classic partition is 12 to 24 MiB.
- When tiles are needed, seeks cost more than bytes in the model. Tiles of 64 to 128 cells beat
  smaller ones, and reading through short gaps beats seeking over them.

## What has been measured

| Experiment | Where | Result | What it does not show |
| --- | --- | --- | --- |
| Grid decoder, quarter degree ([data](../perf/compression-decode-g4.json)) | G4, NetBSD | 301 ms, 290 ns a cell | Tiled streams, reading from a disc, Mac OS 9 |
| Tiled compression, 16-degree tiles ([data](../perf/compression-experiment.md)) | host | 40% of raw size at a quarter degree with DEFLATE; tiling adds 2 to 12% | Decode time of tiles, other tile sizes |
| One-degree then half-degree refinement ([plan](../progressive-resolution-plan.md)) | host; G4 under Tiger Classic for one degree | Levels replace each other in one program | Levels that arrive late, or cover part of the globe |
| Startup outlines from a file (#181, draft) | host tests, Retro68 compile | Bad, short or missing files fall back to the embedded copy | Any run on a Mac, load time, peak memory |
| River layer from a file (#466, draft) | host | 12 to 16 KB file, 73 to 100 KB memory, 20 to 41% more instructions in a moving frame | Mac time, loading after startup |
| County shapes (`research/wi-data-architecture-20261116`) | host | Shapes outweigh every other byte; one full-detail feature decodes to 1.16 MB | Generalized shapes, any Mac |
| Memory ledger ([note](../perf/scene-memory-2026-11-09.md)) | host | Counts the outline scene and frame | The whole program, Mac OS 9 headroom |
| v0.1.5 disc (#343) | G4, from a burned CD-R | The program installs and starts | Reads by the running program |

## Each kind of detail

| Kind | Exists | Missing |
| --- | --- | --- |
| Terrain resolution | Up to four whole-globe grids on X11; one embedded grid on Classic | Grids that cover part of the globe; a cheaper workspace than 49 bytes a corner and 6 a cell |
| Outline detail | One 110m file, no levels | Any finer outline in the program, and its drawing cost while moving |
| Names and dots | Tiers by zoom; at most 256 candidates and 32 names a pass | Behaviour with thousands of places, where a linear search each frame may not do |
| Optional layers | The river experiment | A way to say a layer was asked for and is not there |
| Loading cost | Decoder times above | Any read time from a disc on the target |
| Depth of information | Cards from embedded text; region facts for one edition | Text that is loaded, and released, separately |

## The scenario: usable at once, detail arrives later

| Need | Support today | What breaks |
| --- | --- | --- |
| Wanted versus available | `quality_for` picks from registered levels | The model cannot say "wanted, not here" |
| Late arrival | `RegisterElevation` adds a level | It sets the stage back to moving and starts a new generation (`src/core/app.cpp:522`), so an arrival replaces a finished picture with the moving one until it settles again. It compares sizes only: a different pack of the same size changes nothing |
| Cancelling | Jobs stop when the generation changes | A read has no generation. It needs its own number, so a late one can be dropped without disturbing the picture |
| Ownership | Views borrow bytes that must outlive them (`include/globe/elevation.hpp`, `countries.hpp`) | No holder counts users. `Overlays` keeps plain pointers (`include/globe/overlays.hpp:87`), and names in label lists, cards and hover text point into pack bytes. Replacing a pack needs all of them rebuilt first |
| Bounded memory | A fixed 32 MiB terrain guard | Packs are added, never removed (`src/platform/common/elevation_packs.cpp`) |
| Partial cover | None | Packs must cover the whole globe (`elevation_packs.cpp:62`), and one picture draws from one grid |
| No reads while turning | Nothing reads after startup | A new rule for the loader; drawing must accept "not here" and use the coarser grid |
| Lasting identity | Cities carry a Wikidata number | `Selection` holds a row number (`include/globe/app.hpp:54`), and recorded traces do too (`src/core/trace.cpp:270`). A second edition would select another place. Countries have no lasting number in the pack |
| Tables tied to one edition | A checksum guards name anchors and region facts (`src/data/countries.cpp:89`, `:107`) | Fails safely but completely: any other country file has no country names and no facts |
| Honest wording | Find says how many places this atlas has | No text for "not installed", "still loading" or "could not be read" |

Wording should separate four cases: not in this atlas; in an optional file that is not installed;
being read; and could not be read. Only the first is a statement about the atlas.

## A model of the reads

`atlas/research/slow_volume_model.py` moves a 640 by 480 view through 22 settled views and 399
moving frames: whole globe, Europe, Cairo, the Himalaya, the Andes, and back. It picks a level whose
cells are at most four pixels, the rule the program uses, which gives 1 degree on a whole globe, as today, and 1/16 degree at
the closest zoom. It counts tiles and seeks. Times come from two rough drive figures,
[150 ms and 600 KB/s for a 4x drive, 100 ms and 1,200 KB/s for 8x](https://home.ubalt.edu/abento/315/5multi/multimedia3.html),
plus the measured decode cost. **These are modelled seconds, not measurements of a drive or a Mac.**

Reading a whole layer once, 4x drive:

| Cell | Decoded | Stored | Read and decode | Terrain workspace |
| --- | ---: | ---: | ---: | ---: |
| 1/2 degree | 0.26 MB | 0.10 MB | 0.4 s | 14.3 MB |
| 1/4 degree | 1.04 MB | 0.41 MB | 1.1 s | 57.1 MB |
| 1/8 degree | 4.15 MB | 1.66 MB | 4.1 s | not built |
| 1/16 degree | 16.6 MB | 6.64 MB | 16 s | not built |

Reading tiles only when the view settles, 4x drive, row order, 1 MiB of tiles kept:

| Tile | Seeks | Stored bytes read | Median wait | Longest | Longest, reading through gaps |
| --- | ---: | ---: | ---: | ---: | ---: |
| 16 cells | 270 | 354 KB | 2.4 s | 3.4 s | 1.1 s |
| 32 | 127 | 393 KB | 1.3 s | 1.9 s | 1.1 s |
| 64 | 77 | 532 KB | 0.7 s | 1.2 s | 0.9 s |
| 128 | 46 | 813 KB | 0.5 s | 1.0 s | 0.7 s |

- **Keeping nearby tiles together in the file (Morton order) did not help.** It took 1.6 to 1.9
  times the seeks of plain rows. Reading through gaps, the two orders are close, and which is faster
  depends on the tile size. The layered atlas note leaves this question open; this is one result, for one way of clustering.
- **The cache matters little.** Four times the memory changed the 16 and 32 cell results not at all,
  because the journey rarely returns to a place.
- **Without reads while moving, 64 to 71% of the moving picture still has its detail in memory**, so
  the rest needs the embedded grid. Reading while moving raises that to 97% or more and costs 78 to
  1,759 seeks during movement. That supports the rule of no reads during a drag.

Limits: one scripted journey, not a reader's; every seek costs the average, although short ones are
faster; no spin-up, retries, file system or prefetch; elevation only. Outlines and names have a
different shape on disc and were not modelled.

## The smallest missing evidence

Read time is not the first unknown. The first is whether the program can draw a finer grid that
covers only the visible part, inside the memory it has. If it cannot, no disc layout helps terrain.

A host experiment can answer it, with no disc and no Mac: cut the committed half-degree grid to the
visible cells plus a margin, draw it over the one-degree grid, compare the picture with the whole
half-degree one, and count workspace bytes. Without it, choosing a tile size or an index would be a
guess about a layer that may not be drawable.

Drive timings (#72) come after that, and only for layers finer than a quarter degree.

## Reproduce

```sh
python3 -B atlas/research/slow_volume_model.py
python3 -B atlas/research/test_slow_volume_model.py
```
