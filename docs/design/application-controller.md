# The application controller: who decides what

Status: a map of the code, with proposals marked as such. Written 2026-12-24 for
[#256](https://github.com/jackwillis/poodle-earth/issues/256) against main `0ff7737` plus drafts #417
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
| Whether the highlight needs a new picture | `Effects::recompose` (#418) |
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
line equal. On main and until #419, Classic also repeats the cancel, redraw and highlight comparisons
and the repaint, reshow and release rules.

**Different without a stated reason.**

- Turning country or city names on or off: X11 shows the change at once with `reshow()`; Classic calls
  `present()`, which queues a snapshot. Both respect a held drag.
- The last refined frame: X11 shows it before it sends `RefinementFinished`, Classic after.

## Hidden dependencies

- `Resize` and `RegisterElevation` carry no time. The adapter must send a `Tick` after one that is
  accepted (`Model::stage_needs_time`), or settling starts one delay late.
- Native buffers must exist before `Resize` is sent. A refused allocation sends nothing.
- `recompose` must be acted on after `redraw` is noted. Otherwise the old view is shown with the new
  country outlined. X11 had this fault (fixed in #417). Classic still has it.
- A recorded trace is not the whole state. Night and measuring live in `Overlays`. Names, help and
  hover live in the adapters. The `Tick` after a resize is not recorded
  ([#344](https://github.com/jackwillis/poodle-earth/issues/344)). A replay of messages alone can
  therefore reach the same `Model` and a different picture.
- After #412, a new generation during Refine always asks for a redraw by itself. The extra rule in
  `update()` then only guards against a future message that forgets.
- A second `PointerDown` with no `PointerUp` between ends a hold without the release rule running.
  A frame withheld by the first hold then waits for the next thing that shows a frame.
  Seen by reading; no window system here is known to send it.

## What is left, in order

| | Responsibility | Kind | Needs |
| --- | --- | --- | --- |
| 1 | Classic shows the old view after a Find choice | defect, seen in an emulator | Jack: Classic presentation changes are paused |
| 2 | Classic acts on the shared effects and rules (#419) | refactoring | #418, a native run |
| 3 | Night, measuring and names as messages, so a trace holds all that is shown | design | Jack: it decides whether `Overlays` state moves into `Model` |
| 4 | `pick_at()` and `choose_found()` as one shared function | refactoring | little gain; best when a third front end needs it |
| 5 | One rule for showing the last refined frame | refactoring | native evidence for Classic; the saving is about five lines |
| 6 | Hold ended by a second press | edge case | a decision that it matters |

Not worth sharing: the event loop, wake deadline, throttle and slicing. They answer different
constraints.

## Size, before and after

Code lines without blanks and comments, and branch points (`if`, `case`, `&&`, `||`, `?`), in `apply()`:

| | main | after #417 | after #418 | after #419 |
| --- | --- | --- | --- | --- |
| X11 lines / branches | 77 / 39 | 81 / 38 | 64 / 34 | 64 / 34 |
| Classic lines / branches | 56 / 23 | 56 / 23 | 56 / 23 | 53 / 22 |
| Model comparisons per front end | 3 and 3 | 3 and 3 | 0 and 3 | 0 and 0 |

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
4. Then menus, cards and names. `menu_choice()` and `card_text()` already serve that.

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

## The open decision

D6 accepts some duplication and rejects a coordinator. #418 adds three facts to `Effects` and no new
type. The alternative in #357 is a shared function around `update()`. Both remove the comparisons.
Adding to `Effects` keeps one entry point, and X11's behaviour was identical over 7.2 million lines of
compared output. Neither is needed for a third front end to start. No new ADR is proposed here. If
Jack reads D6 as excluding #418, a D6 amendment is the way forward and #418 should wait.
