# Label halos and cached names

**Status:** experiment on X11, off by default (2026-12-27). Refs #36, #61, #346, #457. The style of
names is the owner's decision; nothing here changes what the program shows. No result below comes
from a G4, NetBSD or Mac OS.

## The question

Every name on the globe is drawn twice: once in white, one pixel down and to the right, then in black.
That protects only one side of each letter. [Typography](../design/typography.md) decided on a "white
halo" and left the method open (experiment E2). This note compares methods and what they cost.

| `--label-style` | What is drawn |
| --- | --- |
| `shadow` (today) | One white copy, down and right |
| `halo4` | White copies above, below, left and right |
| `halo8` | White copies in all eight directions |
| `light` | As `halo8`, with white letters and a black edge |

`--label-masks` draws each name from a one-bit picture of its finished shape, kept by the X server, in
place of one request for each copy. `--label-mark-picked` swaps the colours of the picked name.
`--country-capitals` puts country names in capitals.

## Can the names be read?

Five settled views and two held drags, at 640x480, in Map and Relief. For every pixel of every letter,
the contrast ratio (WCAG relative luminance) with each of the eight neighbours that is not a letter.
The letters were found by comparing a black-text picture with a white-text picture, not by asking the
program. Placement was the same for all styles.

| Look | Style | Share of letter edge below 4.5:1 | Map pixels hidden per letter pixel, letters excluded |
| --- | --- | --- | --- |
| Map, settled | shadow | 2.3% | 0.67 |
| | halo4 | 0.4% | 1.39 |
| | halo8, light | 0 | 1.76 |
| Relief, settled | shadow | 13.9% | 0.67 |
| | halo4 | 2.4% | 1.39 |
| | halo8, light | 0 | 1.76 |
| Relief, dragging | shadow | 49.4% | 0.62 |
| | halo4 | 8.7% | 1.26 |
| | halo8, light | 0 | 1.59 |

The zeros follow from the method: `halo8` puts white beside every letter pixel. The useful numbers are
the shadow's. It is adequate on Map and poor on Relief, worst over deep sea and during a drag. What
`halo4` leaves are corners. By eye, at actual size, `halo4` and `halo8` are close, and `light` reads
well on Relief but looks heavy on Map.

## What it costs

X11 at 640x480, the 375 frames of `tests/data/bench_drag.txt`, about 15 names a frame. Requests and
bytes are exact. Instructions are user-space counts for the software server Xvfb on x86-64, with the
cost of the same run without text subtracted. They rank the methods there; they do not predict a G4.

| Method, depth 24, on the window | Requests a frame | Bytes a frame | Server instructions a frame |
| --- | --- | --- | --- |
| shadow, direct (today) | 64 | 1,333 | 766,000 |
| shadow, masks | 66 | 1,433 | 336,000 |
| halo4, direct | 112 | 2,564 | 1,874,000 |
| halo4, masks | 66 | 1,447 | 369,000 |
| halo8, direct | 176 | 4,205 | 3,352,000 |
| halo8, masks | 67 | 1,466 | 387,000 |

- `light` costs the same as `halo8`.
- All of this is small beside the globe image, 1.23 MB a frame at this size and depth.
- With masks the style hardly matters. A full halo costs this server half of today's shadow.
- The 67 names used by that drag needed 67 masks and 11,816 bytes. 5,937 of 6,004 draws reused one.
- With the off-screen pixmap of draft #461 the order is the same: 441,000 for today's shadow,
  1,887,000 for `halo8` direct and 346,000 for `halo8` with masks.

**Limits and failure.** At most 128 masks and 64 KiB, least recently used out first. If the server
refuses the memory for one mask, all masks go and every later name is drawn directly, with the same
pixels. Making a mask waits for two server replies, once per name.

## Room between names

The shadow needs no room above or to the left of the letters; a halo needs one pixel. With that pixel in
the placed box, over 1,920 views (four zooms, two window sizes):

| Globe radius / shorter side | Views where a country name changes | Country names shown | City names shown |
| --- | --- | --- | --- |
| 0.45 | 363 of 480 | 9,227 → 8,880 | 2,698 → 2,609 |
| 1 | 174 of 480 | 6,563 → 6,453 | 2,633 → 2,560 |
| 2 | 21 of 480 | 1,955 → 1,944 | 1,219 → 1,197 |
| 4 | 4 of 480 | 477 → 475 | 732 → 721 |

So a whole globe loses about 4% of its country names, and a zoomed-in one almost none. Two repaint tests
use a 200x150 globe that has room for one name, and with a halo by default that name no longer fits.

## Classic

Not implemented; from documentation and code only.

- **The built-in outline and shadow styles are not halos.** They hollow the letters out. The Font
  Manager also widens each glyph: `FMOutput.extra` is "the number of pixels by which the styles have
  widened each glyph" ([Inside Macintosh: Text](https://developer.apple.com/library/archive/documentation/mac/Text/Text-212.html)).
  Names would be wider than plain ones, and an outlined copy would not line up under plain letters.
- **Smallest halo:** in `draw` in `src/platform/os9/main.cpp`, repeat the white `DrawText` for the four or
  eight offsets, and add one pixel to the left and top in `measure`. That is four or eight more
  `DrawText` calls per line of text.
- **With masks:** draw the two shapes once into a one-bit offscreen `BitMap`, then `CopyBits` each in
  `srcOr` mode, with white and then black as the foreground colour. `CopyMask` is not needed. Memory is as
  above. Whether this beats `DrawText` on a G4 is unknown.
- **The Systemless emulator** has its own text drawing and substitute fonts. It can show that a halo is
  drawn and clipped, not how Helvetica 9 or 10 looks, nor how long it takes.

## The picked name

The city pointer and the country outline already mark a selection by shape. Swapping the colours of the
picked name adds a cue in the name itself that needs no colour. It shows only when the picked place has a
name on the map.

## If a halo is wanted

`halo8` with masks is the candidate: no weak edge, and the cheapest halo measured. Still needed first: the
owner's choice between `halo4` and `halo8`, a look on the G4 screen, and the cost there. The strongest case
against it is that Map barely needs it and pays the same lost names; and that masks add code
which only a slow server would justify, because on a PC even eight direct copies are cheap.
