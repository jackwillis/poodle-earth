# A canvas-shaped front end, without a browser

2026-12-24, for [#178](https://github.com/jackwillis/poodle-earth/issues/178) and
[#256](https://github.com/jackwillis/poodle-earth/issues/256). Research only. It is not a port, is not
built by CMake, and adds no supported platform.

**Historical.** The code here last built and ran at `f6baf03`, the head of
[#420](https://github.com/jackwillis/poodle-earth/pull/420), and is not kept up to date. To run it again,
check out that revision. Two calls in `canvas_frontend.hpp` no longer fit the shared code since the view
state moved into the model (#422): `Overlays::click()` now returns an optional `Selection` with no `.picked`,
and `ShownFrame::begin()` also needs the model's `View`. The results below are from that revision.

**Question.** After #418, how small is a front end that may not block, may not read a clock, and gets
its turns from someone else? Does the portable code run as WebAssembly as it is?

**Result.**

- The core, `ElevationPacks` and the pixel converter compiled with Emscripten 7.0.5 without a change or
  a warning. The module is 344 KB, with the atlas, one-degree terrain and countries in it, plus 68 KB of
  JavaScript.
- `canvas_frontend.hpp` is about 100 lines before formatting. It handles drags, holds, uncover by the
  page, resize, Find, picking and refinement. The host needs three calls: `message()`, `turn()` and
  `pixels()`.
- Two replayed traces, 156 states: every picture has the same CRC-32 as the native build, and every
  count and selection is equal. Camera values differ by at most 2e-15, so a picture can match while a
  printed double does not.
- `turn()` took at most 2.9 ms under Node on a fast x86-64 desktop at 400x300. That says nothing about a
  phone or an old computer.

**What it does not show.** No browser, canvas, input event, hidden tab, screen or person was involved.
There are no names, cards, cities or menus. The compared pictures are the adapter's RGBA buffer, and
both sides ran this same adapter. It has not been put through the rules in `tests/test_lifecycle.cpp`.

**Found on the way.** `convert_pixels()` writes padding bits as zero, as documented. A canvas reads that
byte as alpha, so the adapter sets it to 255 itself.

Run it at `f6baf03`: `docs/research/canvas-frontend/run.sh BUILD OUT`, with a finished host build of the
same revision. It needs podman and the `emscripten/emsdk` image.
