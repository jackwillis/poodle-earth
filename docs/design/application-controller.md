# The application controller: who decides what

Status: a map of the code, with proposals marked as such. Written 2026-12-24 for
[#256](https://github.com/jackwillis/poodle-earth/issues/256) against main `0a42d9b` plus drafts #417
and #418. It changes no accepted decision. [ADR 0002](../adr/0002-rendering-shared-code-and-usability.md)
D6 still governs what may be shared, and ADR 0008 (#357) is still only proposed.

## One turn of the program

1. The adapter turns a native event into a `Msg`, with the time in it.
2. `update()` changes the `Model` and returns `Effects`.
3. The adapter carries out the effects with `RefineRunner`, `ShownFrame` and its own window system.
4. A finished job comes back as `RefinementFinished`, a pick as `PickResolved`, a wake as `Tick`.

## What the core decides

| Decision | Where |
| --- | --- |
| Camera, click or drag, double click, when to pick | `update()` |
| Moving, Settle and Refine, their delays, which terrain level next | `update()`, `start_refinement()` |
| Whether a late completion counts | `update()`, by generation and level |
| Whether running work is obsolete, whether a refined frame must be replaced | `Effects::cancel_refinement`, `redraw` (#418) |
| Whether the outline or city pointer needs a new picture | `Effects::recompose` (#418), for any change of selection |
| Find session, what the Information card is about | `Model::find`, `Model::information` ([application state](application-state.md), prototype) |
| Whether a drag holds presentation | `presentation_held()` |
| What an uncover, an overlay change and a release may show | `retained_frame.hpp` |
| Full or quick overlays, when names may appear, the progress bar | `frame_settled()`, `labels_ready()`, `bar_progress()` |

## What each front end decides for itself

**Meant to differ.** Keep these native.

| | X11 | Classic |
| --- | --- | --- |
| Native image | `XImage`, sent whole or by band | GWorld snapshot, sent in row slices over several turns |
| Pacing during refinement | upload throttle | slice height follows measured copy time |
| Waiting | `select()` with one deadline | `WaitNextEvent` with one deadline |
| Background | keeps working | starts no work; suspend sends `PointerUp` |
| Names | drawn on the window after each upload | drawn into the GWorld |
| Resize | checks and allocates on `ConfigureNotify` | checks and allocates after `GrowWindow` |

Clocks, fonts, cards, windows, menus and whether the native image is still valid are native too.
Classic must cancel its row slices before it cancels the runner.

**The same by accident of copying.** `pick_at()` / `pick()` and `choose_found()` are nearly line for
line equal. `place_map_labels()` is about 75 lines in each and makes the same choices in the same
order. On main and until #419, Classic also repeats the cancel, redraw and highlight comparisons
and the repaint, reshow and release rules.

**Different without a stated reason.**

- When to keep a released drag's names: X11 decides inside its placement function, Classic before it
  calls it.
- Turning country or city names on or off: X11 shows the change at once with `reshow()`; Classic calls
  `present()`, which queues a snapshot. Both respect a held drag.
- The last refined frame: X11 shows it before it sends `RefinementFinished`, Classic after.

## Hidden dependencies

- `Resize` and `RegisterElevation` carry no time. The adapter must send a `Tick` after one that is
  accepted (`Model::stage_needs_time`), or settling starts one delay late.
- Native buffers must exist before `Resize` is sent. A refused allocation sends nothing.
- `recompose` must be acted on after `redraw` is noted. Otherwise the old view is shown with the new
  country outlined. X11 had this fault (fixed in #417). Classic still has it; draft #421 fixes it.
- A recorded trace is not the whole state. Night and measuring live in `Overlays`. Names, help and
  hover live in the adapters. The `Tick` after a resize is not recorded
  ([#344](https://github.com/jackwillis/poodle-earth/issues/344)). A replay of messages alone can
  therefore reach the same `Model` and a different picture.
- Since #412, a new generation during Refine always asks for a redraw by itself. The extra rule in
  `update()` now only guards against a future message that forgets.
- A second `PointerDown` with no `PointerUp` between ends a hold without the release rule running.
  A frame withheld by the first hold then waits for the next thing that shows a frame.
  Seen by reading; no window system here is known to send it.

## What is left in the adapters, and what would help FLTK

FLTK is the test for sharing: a responsibility is worth moving if a third front end would otherwise
copy it. "Draft" is #184 as it stands. This is from reading its source; it has not been built here.

| Responsibility | Would sharing it make FLTK easier? | State |
| --- | --- | --- |
| Noticing obsolete work and a stale refined frame | **Yes.** The draft copies both comparisons. | #418 |
| What an uncover, overlay change and release may show | **Yes.** The draft has its own rule. | shared already; adopt `retained_frame.hpp` |
| Night, measuring and names wanted | **Yes.** The draft has none of them; it would need three effects and one message instead of its own state. | prototype, see below |
| Choosing which names to draw: cache, cadence during a drag, keeping names steady, countries before large before small cities | **Yes, the most code.** About 75 lines in each front end; the draft draws no names yet. | not started, see below |
| Turning a pick or a Find choice into a card and a message | **A little.** About 12 lines each; the draft's pick does not yet send `PickResolved`. | not started |
| Reading the packs and connecting scenes, overlays and runner | **A little.** About 15 lines, and easy to leave a step out. | not started |
| Showing the last refined frame before or after `RefinementFinished` | **No.** About five lines, and Classic needs native evidence to change. | leave |
| Showing cards, menus, help, Preferences | **No.** Their contents are shared already (`InfoCard`, `menu_choice()`). The rest is widgets. | leave native |
| Event loop, wake deadline, upload pacing, row slices | **No.** FLTK brings its own loop and draws from a cached image. | leave native |
| Pixel format, native image, resize allocation, fonts, clocks | **No.** Different on every system. | leave native |

### Names: the next piece worth sharing

`place_labels()` already takes a function that measures text, so the loop around it has nothing
native in it except the choice of font. A portable function could own the cache and the order, and
ask the front end to measure a string in one of three sizes. Drawing stays native. The counters the
Classic timing build logs must keep their meaning, and the result must be the same placement for the
same measurements. This changes Classic presentation code, so it waits for the native evidence, but
the X11 half can be proved by comparing placements.

### Night, measuring and names wanted

Draft #422 moves them into `Model`, with a trace verb. X11 output is identical, and so are the
settled pictures in an emulator. Jack chose this direction on 2026-12-25; the draft is still to be
reviewed. It does not make a trace a complete visual replay: the sun's time, units and native
presentation are not in it.

## What is left, in order

| | Work | Kind | Needs |
| --- | --- | --- | --- |
| 1 | Classic shows the old view after a Find choice (#421) | defect, seen in an emulator | the round after `0a42d9b` has run on a G4 |
| 2 | Classic acts on the shared effects and rules (#419) | refactoring | #418; then the same round as #421 |
| 3 | Night, measuring and names wanted in the model (#422) | direction chosen | review; #421; a native run |
| 4 | Choosing which names to draw, in one place | refactoring | not to start yet; best planned with map styling and FLTK |
| 5 | `pick_at()` and `choose_found()` as one shared function | refactoring | little gain until a third front end needs it |
| 6 | Hold ended by a second press | edge case | a decision that it matters |

## Size, before and after

Code lines without blanks and comments, and branch points (`if`, `case`, `&&`, `||`, `?`), in `apply()`:

| | main | after #417 | after #418 | after #419 |
| --- | --- | --- | --- | --- |
| X11 lines / branches | 77 / 39 | 81 / 38 | 64 / 34 | 64 / 34 |
| Classic lines / branches | 56 / 23 | 56 / 23 | 56 / 23 | 53 / 22 |
| Model comparisons per front end | 3 and 3 | 3 and 3 | 0 and 3 | 0 and 0 |

Counted before main took #409, which added drag logging to the Classic function.

#417 moves the release rule into X11's `apply()`, which is why that column grows. The Classic function
hardly shrinks. What it gains is that the rules are the ones the generated tests run.

## What a new front end must do

It owns a framebuffer, a native image, one wake deadline and two flags: a render is owed, and the
framebuffer is ahead of the image. For each message:

1. Read `presentation_held()`, then call `update()`.
2. `cancel_refinement`: stop native work on the old frame, then `RefineRunner::cancel()`.
3. `refine`: `RefineRunner::start()`. Note `redraw`.
4. `recompose`: ask `retained_reshow()`. `present_only`: ask `retained_repaint()`.
5. After `PointerUp`: ask `retained_publish_on_release()`.
6. `pick`: `Overlays::click()`, then send `PickResolved`.
7. After an accepted resize send a `Tick`. Otherwise keep the new wake.

On each turn: send a due `Tick`, render if one is owed, step the job, send `RefinementFinished` from
`take_outcome()`, and show the frame if it is ahead and no drag holds it.

`tests/test_lifecycle.cpp` states what must then be true and generates the input. To check a new front
end, give it the same steps, as `tests/test_x11_lifecycle.cpp` does with the real X11 adapter.

### FLTK (#183, draft #184)

The draft's `apply()` makes the same generation and stage comparisons and has its own release rule. It
predates `take_outcome()`, `Selection` in `Model`, and held uncovers.

1. Update the draft to current interfaces and use the effects. This removes both comparisons.
2. Replace its release and publish conditions with `retained_frame.hpp`.
3. Drive it with the generated steps before looking at widgets.
4. Then menus and cards. `menu_choice()` and `card_text()` already serve that.
5. Names last, and only after the choosing is shared. Otherwise the draft needs a third copy.

Its cached RGB image already answers an uncover without converting again.

### WebAssembly (#178)

A page may not block, so the loop turns inside out: input handlers send messages, the frame callback
runs one turn, and the turn returns how long the page may sleep.

[An experiment](../research/canvas-frontend/README.md) tried this. The portable code compiled for
WebAssembly without a change. An adapter of about 100 lines, with no clock, wait or callback of its own,
drew the same pictures as the native build. It is not a port: no browser has shown it.

1. Decide whether a browser build is wanted at all; #178 is research only.
2. Put the adapter behind a canvas, with alpha set by the adapter: `convert_pixels()` writes padding
   as zero, which a canvas shows as transparent.
3. Decide what a hidden tab does. Frame callbacks stop there, so it behaves like Classic in the
   background, and a drag should end the same way.
4. Names need native text measuring, as on the other front ends.

## The D6 decision

D6 accepts some duplication and rejects a coordinator. #418 adds three facts to `Effects` and no new
type. Jack confirmed on 2026-12-25 that this fits D6, and that work continues with Model, Msg,
`update()` and Effects rather than a second entry point such as the one in #357. ADR 0008 itself is
still Proposed; closing it out is a separate decision.
