# River experiment: ranks 3 and 4 in the X11 reader

**Status:** experiment, 2026-12-27. No format, choice of rivers or data is approved, and no river file is in the repository.
Refs #31, #53. It follows [the river layer options](river-layer-options.md) and uses the rules of
[the river report](../../atlas/reports/main-rivers-2026-12-26.md).

## Try it

```sh
python3 atlas/research/river_file.py CACHE rivers.gatl --rank 4
poodle-earth --rivers rivers.gatl
```

`CACHE` holds the locked Natural Earth archives. Without `--rivers` nothing changes. A file that is damaged, or does not fit in
memory, is reported and the atlas is shown without rivers.

The options note proposes version 2 of the line format. The experiment commits to less: the same layout under version
`0x8001`, whose high bit marks an experiment, with layers 3 (river) and 4 (line through a lake). `Atlas::parse` still refuses these
layers, and only `Atlas::parse_rivers` reads them.

## Rank 3 and rank 4

Whole rivers and complete systems, simplified to 0.05 degrees with every meeting point kept.

| | Rank 3 | Rank 4 |
| --- | --- | --- |
| Named rivers | 82 | 124 |
| Connected systems | 30 | 48 |
| Systems that reach the sea; the others join lakes | 28 | 46 |
| Mouths | 59 | 83 |
| Mouths over 10 km from the 110m coast; over 50 km | 50; 14 | 67; 18 |
| Lines; points | 298; 2,629 | 427; 3,600 |
| File, with header and credit | 12,004 bytes | 16,404 bytes |
| Memory for the lines | 72,632 bytes | 100,064 bytes |
| More work in a moving frame | 20 to 30% | 29 to 41% |
| More work in a settle | 2 to 5% | 3 to 6% |

Rank 4 loses nothing and adds, among others, the Rhine, Seine, Dnieper, Oder, Ural, Tigris, Orange, Senegal, Benue, Magdalena,
São Francisco, Tocantins, Salween, Xi, Kolyma, Nelson, Snake and Arkansas.

Work is instructions counted on a Linux x86-64 host (Valgrind; `globe-bench`, 640x480, Map look, three places, globe radius 192 to
1,292 pixels). It is not time, and says nothing certain about a G4.

## What the experiment showed

- **Whole globe:** rivers are faint clutter. The experiment draws them from a globe radius of 300 pixels, about five zoom steps
  in from the opening view at 640x480 (radius 192). The number is provisional.
- **Continent:** both ranks read well.
- **Region:** rank 3 leaves western Europe without the Rhine and Seine, and shows the Euphrates without the Tigris.
- **Color:** one blue for both kinds of line. It is clear on desert and grass and weak on forest green.
- **Fit:** mouths miss the coarse coast, and blue ocean cells reach inland of it. This shows at regional zoom.
- **A limit in the renderer:** a settle lists its line pixels, up to a sixteenth of the frame, and scans the whole frame if there
  are more. Rivers passed that limit over Europe and south Asia at radius 309, and the settle then needed over 50% more work. When
  rivers are drawn the list is now an eighth of the frame: 76,800 more bytes during a settle at 640x480.

## Not covered

Mac OS 9, NetBSD and any real PowerPC; a drag by hand; names, selection or identity; finer detail; a review of each river.

## For the owner

Whether rivers should go on, with which rank, from which zoom, in what color, and whether they stay on while the globe moves.
