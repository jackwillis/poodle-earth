# A colored globe while it moves (experiment, 2026-12-27)

Status: research, off by default. The owner's choice of 2026-11-02, plain vectors while moving
([terrain.md](../terrain.md)), stands until he changes it. Nothing here was measured on a G4, in Mac OS 9
or on NetBSD. Issues: #25, #30, #34, #97, #388.

## Question

Can the land and sea keep their colors while the globe is dragged, at a cost a 400 MHz class machine
could bear, without touching the settled picture?

## What was tried

All with coastlines and borders at full resolution on top. *Texture* is the geographic detail; *step* is
how many screen pixels, on each side, share one sample. They are independent.

| Fill | How |
| --- | --- |
| plain lines | today's moving frame |
| gray mask | the existing `TerrainScene::draw_base`, 36 x 18, off since 2026-11-02 |
| forward cells | each texel projected as a flat polygon, corners shared |
| sampling | for each block of pixels, find the place on the globe and read its color (`MovingGlobe`) |

`MovingGlobe` averages a texture for each look from the embedded elevation and class grids, once. A texel
is land or water, whichever has more cells, and never a mix. Drawing uses 32-bit integers: three
multiplies, one divide and four table reads for a sample. The NetBSD GCC 12.5 `-O2 -mcpu=7400` output has
no library call in that loop. There is no per-pixel trigonometry and no allocation in a frame.

ADR 0001 and `terrain.md` rejected inverse projection for the *settled* globe. This is only about the
moving frame. A table of sphere depth by distance from the center replaces the screen-sized table of
#388, so nothing is rebuilt when the zoom changes and the view may roll.

## Cost

Linux x86-64, GCC, Release. Instructions a frame are from Callgrind over 12 views; times are host medians
over 72 views. Thousands of instructions, 640 x 480:

| Part | radius 220 | radius 440 |
| --- | --- | --- |
| clear and ocean disc | 213 | 261 |
| coastlines and borders | 2,610 | 2,995 |
| gray mask | 817 | 872 |
| forward cells 90 x 45, Map / Relief | 1,909 / 5,383 | 1,967 / 5,538 |
| forward cells 180 x 90, Map / Relief | 4,721 / 11,700 | 4,912 / 12,289 |
| sampling, step 1 | 15,705 (0.90 ms) | 31,609 (1.76 ms) |
| sampling, step 2 | 4,171 (0.24 ms) | 8,297 (0.46 ms) |
| sampling, step 3 | 1,930 (0.12 ms) | 3,797 (0.22 ms) |
| sampling, step 4 | 1,157 (0.08 ms) | 2,238 (0.14 ms) |
| city dots for this zoom | 17 | 25 |
| choosing city names, made-up text widths | 21 | 35 |
| pack to 32 bits / to 16-bit RGB555 | 3,086 / 6,764 | 3,086 / 6,764 |

- Sampling costs the same for every texture size and both looks. Forward cells cost more in Relief,
  because the sea is drawn too, and grow with the texture.
- At 1024 x 768, radius 480: steps 2, 3 and 4 take 17,498, 7,982 and 4,710; the lines take 3,792.
- Memory: 294,022 bytes for a 360 x 180 texture, 99,622 for 180 x 90 (both looks, and 35 KB of tables).
  No working memory is added in a frame. Building takes 1.5 and 1.1 ms on the host.
- City dots and the choice of names are a small share. Drawing the text natively was not measured.

**A guess at the G4, not a measurement.** Earlier G4 figures for four other parts (gray mask 4.27 ms, moving
frame 10.2 ms, settle 213 ms, 32-bit packing 6.94 ms) give 2.2 to 5.2 ns for each host instruction. The
compilers, the views and the kind of work differ, so take this only as an order of magnitude. At radius 220
it puts step 2 at 9 to 22 ms, step 3 at 4 to 10 and step 4 at 3 to 6, on top of about 17 ms of drawing and
packing now. Zoomed in, double that. Mac OS 9 is not covered by any of it.

## How it looks

- The gray mask and forward cells of 90 x 45 leave coarse land outside the coastlines.
- Sampling 180 x 90 already follows them. 360 x 180 with step 2 is close to the settled picture.
- Step 4 is still easy to recognize in a still picture. In motion the blocks shift: over a 20-frame drag about
  8% of the disc's pixels changed between frames with plain lines, and 13 to 16% with any of the three
  sampled settings. Whether that reads as shimmer is for a person to judge.
- Zoomed in to radius 1100, one-degree cells are visible, as they are in the settled Map.

## The end of a drag

The refinement starts over the colored frame, as it does over a zoom preview, so color does not
vanish at release. The final pixels are the same. It has a price: a refinement over a picture draws every
ocean cell ([ADR 0004](../adr/0004-map-ocean-skip.md)). Instructions for a whole settle, radius 220:

| Look | over a cleared globe | over the colored globe |
| --- | --- | --- |
| Map | 44.3 million | 93.6 million |
| Relief | 70.9 million | 93.5 million |

So the Map settle about doubles. The code does the same for a settle after a zoom today (not timed here). Three ways out, none
taken here:

1. Clear first, as today. The color vanishes for a moment and comes back.
2. Keep showing the colored frame until the settle is complete, as a paused drag does. No growing
   circle is seen, and repainting an uncovered window needs care (#267).
3. Let a refinement over a picture skip ocean cells. A later pass restores untouched pixels to ocean, and in
   a throwaway build the cost fell to 61.9 million with the same settled picture in the views tried. Two tests failed: one states ADR 0004's
   rule, the other found a different frame kept for zooming. It needs its own study and a change to the
   accepted ADR.

## Checks

`tests/test_moving_globe.cpp` compares every pixel with a separate double-precision inverse projection
over 96 random views (both poles, any heading, radius 30 to 1,800, steps 1 to 5, four textures). A pixel may
differ only beside a texel's edge: 0.12 degrees, 0.5 at the poles and 1.2 at the rim. It also checks the
texture against the grids, the clip, that the option off gives today's frame byte for byte, and that the settled frame is the same
with it on. Eleven deliberate faults were each caught. The first version of the sampler had two axes
exchanged; timing and checksums looked fine, and the pictures showed Asia over Africa.

## Try it

    poodle-earth --moving-globe 360:2      # texture width : step
    globe-moving-globe-bench picture-sample relief 220 640x480 360 2 1 out.ppm

## If it goes further

1. Jack looks at a drag and says whether color is wanted, and how coarse it may be.
2. Time step 2, 3 and 4 on the G4 with this bench. Drop it if step 4 adds more than he accepts.
3. Choose one of the three ways to end a drag.
