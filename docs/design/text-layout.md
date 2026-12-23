# Portable text and label placement (#36)

**Status:** Portable placement and native drawing are implemented. The rasterization alternative
below remains a proposal. [Typography](typography.md) records the policy of using installed system
fonts with fallbacks and without bundled font or glyph data.

## Where the earlier research stands

The experiments on `claude/typography-design` (now merged, `tools/typography-experiments/`) remain
as evidence only: libschrift about 8 KB code and 45 KB library heap, FreeType about 209-287 KB code
and 29-40 KB heap, a 1-bit glyph pack about 6 KB per face and size. They were measured on x86-64
with stand-in fonts, are not PowerPC numbers, and are not like for like. The owner's decision makes
them moot for production: no libschrift, no FreeType, no bundled fonts or glyph packs. Do not
restart them unless a concrete system-font limitation appears. An installed proprietary font is not
permission to copy or redistribute its outlines or its rasterized glyphs; drawing through the OS is.

## Implemented boundary

1. The caller picks a batch of up to `kMaxLabelCandidates` (256). Each `LabelCandidate` has a
   borrowed text view, an Earth-centered `Vec3` anchor, a priority and an optional caller source
   index. `LabelRole::area` and `LabelRole::point` describe the kind of label. Font selection uses
   separate `FontRole` values such as `country_name`, `city_large` and `city_small`.
2. `place_labels` projects anchors through the shown camera and considers higher priorities first,
   breaking ties in input order. It clips placements to the viewport and globe disk.
3. The native `MeasureLabel` callback returns `LabelMetrics` with left and right bearings, ascent
   and descent, or no value when the run cannot be measured. Width limits can wrap names at spaces
   into up to three lines. The last line takes the remaining text.
4. `LabelSide::center` centers a label. If its box would occupy an avoid box, it tries up, down,
   right and left, in that order, and drops the label if none fits. `LabelSide::right` puts the
   label beside its marker and drops it if the box collides. Both cases reject overlap with earlier
   placements in the batch.
5. The output span holds at most `kMaxPlacedLabels` (32) accepted labels per call. A `PlacedLabel`
   contains the candidate index, first baseline, measured box and optional fixed line slices and
   pitch. The placer uses fixed work arrays and retains no text. `label_runs` uses the candidate's
   text with each placement to produce the positioned native text runs.

Both Classic and X11 measure and draw with installed fonts over settled frames. The glyphs stay
out of the portable terrain and zoom-preview source images. The label-placement tests inject a
metrics callback; platform typography and drawing have their own evidence. Entity-aware
label hit testing is a separate [proposal](entity-navigation-contract.md).

## Implemented native drawing and proposed platform rasterization

| | A. Native drawing (QuickDraw, X11 text) | B. Platform glyph bitmaps composed by the core |
|---|---|---|
| Transparency | needs the label drawn over the finished window, or with `srcOr` into the GWorld | core controls alpha and the overlay stays out of the frame |
| RGB565 composition | none: the OS draws into its own port | core blends into `Framebuffer`; one more conversion path |
| Clipping | OS clip region | core clips |
| Platform integration | real system fonts, hinting, antialiasing for free | needs a bitmap source per platform (QuickDraw into a scratch GWorld, X11 pixmap), the part most likely to differ |
| Complexity | low | high: caches, glyph surfaces, memory ledger entries (#55) |
| Memory | none held by Globe | a glyph cache the ledger must account for |
| Performance | one OS call per label; labels drawn once per settled frame | cheaper to redraw with the frame, dearer to build |

Native drawing (A) is the current path. The two adapters can produce different glyph pixels from
the same portable placement rules. Platform glyph bitmaps (B) remain an alternative for a concrete
need such as labels baked into exports (#43). The historical one-label QuickDraw probe was proposed
before native drawing landed. The [v0.1.3 release notes](../release-notes-0.1.3.md) record a release
with native country and city labels accepted on Classic. Label-specific performance still needs
measurements with the target fonts and workload.
