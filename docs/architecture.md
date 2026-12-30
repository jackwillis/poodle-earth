# Architecture — as built

The [decision records](adr/) explain the architecture. The [backlog](backlog.md) tracks later work.

| Layer | Responsibilities |
| --- | --- |
| `include/globe`, `src/core` | Geometry/projection, camera interaction, pure Model/Msg/update/Effects, pack-local selection, quality/style, cursor/button intent, trace parsing and formatting, shared font roles |
| `src/data` | Bounded GATL, GELV, GPOL and GPLC pack views, GGRD decoding for land classes, CRC and endian handling |
| `src/render` | RGB565 framebuffer, exact lines and spans, shaded triangles, cached scene vectors/caps, bounded cancellable terrain jobs (line layer, ring passes, limb pass), country and city picking with the core, city markers, portable label placement (`label_layout`), city hover lookup and dwell (`hover_name`), `RefineRunner`, `ZoomPreview`, `ShownFrame`, and night, measure, country highlight, selected-city pointer, progress, scale and compass overlays |
| `src/platform/common` | Pixel-layout conversion, file/import bounds, CLI/timing helpers and the clock seam |
| `src/platform/x11` | Main window, utility toolbar and looks palette, native cursor mapping, scrolling information window, native labels and city tooltip, select-based wakes, XImage conversion/submission/readback |
| `src/platform/os9` | Classic non-Carbon PowerPC application, GWorld/CopyBits with adaptive row slices, Toolbox information card and native labels, Microseconds and GetDateTime clocks, wake-driven WaitNextEvent |
| `src/platform/bench` | Trace replay, refinement profiler, line-layer and zoom-preview timing and isolated moving-base timing |
| `tools` | Modern pack builders, embedded resources, policy/portability checks, edition builds and size experiments |

Portable code has no OS headers or clock reads. Time enters messages. `update()` returns effects
such as redraw, present-only, pick, refinement and wake requests. It also says when work already
started is obsolete (`cancel_refinement`, set exactly when the generation changes) and when
something drawn over the frame changed (`recompose`: the selection, night or the measured points), so
an adapter need not compare the model before and after a message. Both front ends act on these (#256). A Resize or
RegisterElevation carries no time, so the adapter sends a Tick right after one that is accepted
(`stage_needs_time`). X11 Expose is a `Repaint` message: the adapter resends the retained packed
XImage when a frame is valid and redraws native labels when `labels_ready` or
`country_labels_during_drag` allows them.
Classic update events use their own presentation path.

`tests/test_lifecycle.cpp` runs generated input through `update()`, `RefineRunner` and
`ShownFrame` with one simulated adapter that shows whole frames, as X11 does, and one that shows
row slices, as Classic does. It checks what each may show and when. Faulty adapters in the same
file must fail it. A new front end can be checked against the same rules.

### Compositing order

Both front ends build what is on screen in this fixed order. A future layer declares which step
it belongs to and what invalidates it; there is no general layer framework.

1. The terrain framebuffer, written by `RefineRunner` and the moving-frame renderer.
2. `ShownFrame` raster overlays on a copy, or on stashed rows of the frame (night, measure,
   country highlight, selected-city pointer, scale, compass, progress bar). Clearing one needs no re-render.
3. Conversion into the native image: the packed `XImage` on X11, the GWorld on Classic.
4. Native-font labels: country names, then large cities, then the other cities.
   - Classic draws them into the GWorld right after conversion, clipped to the converted rows,
     so every `CopyBits` slice and update event carries them and no copy erases them.
   - X11 cannot draw text into an `XImage`, so it puts the uploaded rows into an off-screen pixmap
     with `XPutImage` and draws there the labels whose boxes meet those rows (`label_meets_rows`).
     The pixmap always holds the whole picture last shown (#457).
5. The native pixel copy: one `XCopyArea` from the pixmap on X11, `CopyBits` of a GWorld row slice
   on Classic. The window never shows a globe without its names.
6. The X11 hover tooltip, on the window.

The pixmap is the X server's memory: one globe-sized image, 2 bytes a pixel at depth 16 and usually
4 at depth 24. If the server refuses it, X11 accepts the size anyway and does steps 4 and 5 on the
window, names after the globe; the pixels are the same but the names can flicker. `--stats` reports
which way as `offscreen_picture`. `tests/test_x11_presentation.cpp` checks both.

Labels appear from the first Refine frame after release (`labels_ready`: `stage == Refine` and
presentation not held by a drag), over terrain that may still be refining. Overlays, hover and
the progress bar wait for `frame_settled`. Each front end places labels once per
`LabelPlacementKey` (generation, viewport size, which name sets are on, a font revision, the selected city) and
redraws from that placement on every other conversion, upload or resend
(`include/globe/label_cache.hpp`, #256).

During a held drag, country names follow each new camera view on the moving frame; city names stay
hidden until the released view reaches `labels_ready`. Each drag frame places the country names the
previous frame showed first (`previous_country_candidates`, `place_labels`' `first`), so a shown
name keeps its place and its slot under the cap instead of flickering as neighbours and dots shift.
Names are chosen afresh only every Nth drag frame (#346; N defaults to 4, the owner's choice
of 2026-12-23; X11 `--drag-label-cadence N`, Classic `GLOBE_DRAG_LABEL_CADENCE=N` at build time,
1 = every frame); the frames between move the chosen names with their anchors
(`reattach_labels`) and drop any that leave the view or collide, without adding new ones. Moving
frames draw no city dots, so reattached names do not check them. Settled and post-release
placement keep plain priority order. On release, the normal model redraw
restores the graticule if needed. Otherwise X11 uploads the existing framebuffer, and Classic
refreshes the GWorld snapshot from it before submitting rows. This clears or upgrades drag
labels and publishes any refinement completed during the pause without rerendering the terrain.

A click below drag slop can request a pick without changing the camera, stage or generation.
The front ends handle `Effects::pick` with `Overlays` and dispatch `PickResolved` to store
`Selection` in `Model` without changing the camera, stage or generation. The value is empty
(`Nothing`) or a pack-local country or place index. The front ends use it for country
highlighting, for the selected-city pointer and to derive cursor intent. Card presentation stays in the adapters and `Overlays`.

`Model::view` holds what the reader asked to see over the globe: night, measuring and its points,
country names and city names. `SetShown` changes one of them, and a click while measuring places a
point in `update()`. `Overlays` draws from the value it is given. Whether names can be drawn and
where the sun is stay with the front end ([view state](design/view-state.md)).

`Model::find` and `Model::information` hold the Find session and what the Information card is about.
The results and the card text are derived from them (`FindList::follow`,
`Overlays::information_card`). Messages that only change these never touch the camera, generation,
refinement or frame. This is a prototype ([application state](design/application-state.md)); Classic
does not use it yet.

Traces can replay the selection with `picked none`, `picked country INDEX` or
`picked place INDEX`. X11 `--script` and `globe-bench` skip a malformed trace line by default;
with `--strict-script` (X11) or `--strict` (bench) they fail and name the line instead, and every
CI trace replay uses those flags (`src/platform/common/trace_script.hpp`). An active drag or camera, size, data or style change can invalidate old
screen work. Wheel and core commands keep the current stage, generation and refinement work
when they leave the camera, rendered layers and terrain style unchanged. This includes zoom at
either limit, aligning an already north-up view and switching drag modes. The drag mode still
changes how subsequent input moves the camera.

Atlas views borrow their backing bytes. Decoded grids, cached unit vectors, shading indices and
workspaces allocate at load. Refinement can allocate a line layer and pixel list when a job starts,
and the zoom preview allocates its snapshot framebuffer as needed. Overlay compositions can
allocate a copy when the frame size changes. `Overlays` reuses `HighlightScratch` for the full
country dither fill. Its ring, polygon and crossing vectors grow if a view or country needs more
capacity. The standalone fill overload creates its own scratch. The zoom column table and
stashed rows in `ShownFrame` also grow on demand and reuse capacity.
`tests/test_steady_alloc.cpp` checks for zero counted C++ allocations in repeat highlight
composes, shown frames and zoom previews after warm-up on the host. This evidence applies to
those inputs and capacities.

The label placer uses fixed working storage and caller-supplied spans. The front ends reserve
candidate and marker-box vectors, and X11 also reserves its drawn-city index vector. Those
reserves are a caller responsibility.

Only the current generation/token may use a terrain projection workspace. Moving views draw
outlines, or, while only the zoom changes, a scaled copy of the last finished terrain frame with
fresh lines on top (`ZoomPreview`). A settled refinement draws its lines into a private layer first
and shows them, then paints the terrain in 16 ring passes outward from the view center and one
final pass over the cells clipped at the horizon, compositing the layer after each pass; the final
image is defined by the order in `docs/refinement-order.md` and does not depend on the focus or on
what was on screen before. Antarctica and water classification precede palette lookup. Runtime
formats remain unchanged by these appearance choices. A finished refinement reports its own
generation and level. Aborted work stays unfinished in presentation and does not advance the
refinement level, mark a new settled camera or publish a final frame.
Each front end registers the elevation grids it can supply with `RegisterElevation`, and the model
chooses refinement levels only from those. A terrain job given a grid whose dimensions differ from
those registered for its level (or a grid for a level with none) is refused before it draws:
`RefineRunner::start` returns false and the outcome reports a grid mismatch. The check compares
dimensions only. A level with nothing registered refines vectors only.

X11 sleeps in select when idle; OS 9 uses WaitNextEvent with a long interruptible wait and a mouse
region. A pending stage deadline or bounded refinement work wakes the loop. RGB565 converts to
XImage masks/order or big-endian QuickDraw RGB555, then submits complete regions. X11 readback
is exercised at 16- and 24-bit depths under Xvfb. The [v0.1.3 release notes](release-notes-0.1.3.md)
record owner acceptance on a Power Mac G4 running OS 9 for build `6194516`. Current code changes
need their own native evidence.

The full and floppy builds select data/front end at build time. Full includes country/city data
and local elevation imports; the OS 9 proof is intentionally smaller. Baked arrays remain immutable.
A proposed independent fetch library is [design only](fetch-design.md), with no dependency on the
rendering core. [Terrain measurements](terrain.md), [format specifications](elevation-format.md)
and [toolchain evidence](toolchain.md) document practical limits.

## Planned entity/navigation boundary

The [2026-11-10 product brief](design/product-direction-2026-11-10.md) extends the atlas direction. [Draft ADR 0005](adr/0005-entity-identity-and-navigation.md) and the [shared interface proposal](design/entity-navigation-contract.md) describe future stable identities, bounded resource-independent navigation references and native-font label interaction. These are design contracts awaiting prototypes and review, not changes to the as-built layers above. Production picking uses the row indices supplied by GPOL/GPLC. Stable reference publication, resolver results and navigation history remain proposals.
