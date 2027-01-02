# What each change invalidates, and what is redone (audit, 2026-12-27)

Status: research, with one small change. It asks whether the parts of the picture could be kept current
independently of each other, for #114, #256 and #56. Proposes no framework and changes no ADR.

## Words

- **Current**: made for the view and settings the model has now. **Quality**: how fine it is. They are
  separate. Plain lines for this view are current and rough; finished terrain for the last view is fine
  and obsolete.
- **Approved**: the last coherent picture put in the native image ([retained_frame.hpp](../../src/platform/common/retained_frame.hpp)).

## Dependencies

One number, `Model::generation`, stands for the view, the lines shown, the look and the terrain data. It
goes up when any of them changes.

| Part | Really depends on | Checked against today | Redone too often? |
| --- | --- | --- | --- |
| Atlas, elevation, country and city data | the installed files | parsed once at startup | no |
| Projected and filled terrain | view, look, elevation grid | generation, and the scene's token | yes: also for the graticule and borders |
| Zoom preview (finished terrain without lines) | orientation, look, size | exactly those | no |
| Coastlines, borders, graticule | view, look, which lines are on | generation; drawn with the terrain | with the terrain |
| City dots | view, city classes | drawn after each refinement band | with the terrain |
| Name placement | view, name sets, fonts, city dots, selected city | `LabelPlacementKey`, by generation | yes: also for lines and the look |
| Names in a held drag | the anchors and the view | `reattach_labels` | no |
| Drawn text | the name and font | nothing kept; drawn at every presentation | cost only |
| Country highlight, city pointer | selection, view | drawn on a copy at each presentation | no |
| Hover name | pointer, view, names shown | dropped at each new presentation | no |
| Night | view and **the clock** | the sun is up to 30 s old, but only when something else redraws | **no: too seldom** |
| Measurement | its points, units, view | drawn on the copy; card remade with the units | no |
| Information card | selection, units | made when they change | no |
| Scale, compass | view, units | drawn at each presentation | no |
| Native image | all the above, size, pixel format | the `RetainedRepaint` and `RetainedReshow` rules | no |

## States of a part

| | Terrain | Names | Overlays |
| --- | --- | --- | --- |
| Requested | `refine_target` | name settings | overlay settings, selection |
| Available | `elevations`, `ElevationPacks` | fonts | the copy could be allocated |
| Working | `RefinementJob` | none: placed in one call | none |
| Current result | `RefineOutcome::finished()` | the key matches | the last conversion |
| Obsolete | `RefinementFinished` with an old generation is ignored | the key differs | next presentation |
| Failed or reduced | refused grid is counted; no snapshot means no preview | no font: no names | **no memory: silently not drawn** |

The table already covers the terrain. The one gap is the last cell. When the copy cannot be allocated,
`Overlays::compose` returns null and the picture goes up without the highlight, the pointer or Night, while
the menu still shows Night as on.

## Measured

A settled 640 x 480 view in the real X11 adapter under Xvfb, one change, then run until settled:

| Change | View moved | Refinements | Placements | Names missing on the way, before | after this change |
| --- | --- | --- | --- | --- | --- |
| window uncovered | no | 0 | 0 | 0 of 24 | 0 |
| Night, units, a country selected | no | 0 | 0 | 0 of 24 | 0 |
| a city selected | no | 0 | 1 | 0 of 24 | 0 |
| graticule, borders | no | 1 | 1 | **24 of 24** | **0** |
| Map or Relief | no | 1 | 1 | **24 of 24** | **0** |
| zoom, turn | yes | 1 | 1 | all | all |
| drag, pause until refined, release | yes | 1 | 2 | 0 of 31 | 0 |

The names came back in the same places every time, so taking them down gave the reader nothing.

## The change

Names and city dots now stay while a view already on screen is redrawn for its lines, its look or new
terrain data. `ReleasedDragNames`, which did this for a released drag (#396), covers both cases. The terrain
is still refined again. Reusing it for the graticule and borders would save most of that work, since the
finished terrain is already kept without lines for the zoom preview. It was left out: readers rarely change
them, and the kept terrain has stray line pixels outside the globe's rim that would have to be removed first.

`test_settle_history` checks the property any such reuse must keep: a settled picture depends only on the view
and its settings. Sessions of zooms, turns, look changes and jobs cancelled part-way, cut into steps
of 1, 64, 5,000 and random sizes, end on the same pixels as a view rendered from nothing.
A trial that let a refinement skip ocean cells over an existing picture, which
[ADR 0004](../adr/0004-map-ocean-skip.md) rules out, also ended on the same pixels in all of them. What
the reader sees on the way was not studied.

## What this says about the larger idea

- For nearly everything readers do, the view changes, and then every part on the globe is obsolete at once.
  Separate validity cannot save work there. A better moving frame can.
- The parts that do not depend on the view (selection, units, Night, cards) are already separate.
- So there are two misplaced dependencies to correct, not a system to build: names on `generation`, corrected
  here, and Night on the clock.
- That changes if layers readers often switch arrive, or if data arrive while the reader looks. New
  terrain then goes through `RegisterElevation`, which returns the view to plain lines
  first. That is the next thing to change, when a pack can load at run time.

## Not established

Nothing was run on a G4, in Mac OS 9 or on NetBSD. The Classic change is only cross-compiled.
