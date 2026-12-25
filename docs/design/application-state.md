# Application state: one atlas, several native interfaces

Status: a prototype and a proposal, 2026-12-25, for
[#114](https://github.com/jackwillis/poodle-earth/issues/114) and
[#256](https://github.com/jackwillis/poodle-earth/issues/256). Jack chose the direction on 2026-12-25:
what the reader means moves into `Model` step by step. The code described here is not on `main`, no
release needs it, and nothing here accepts or changes an ADR.

The [application controller](application-controller.md) covers the globe's frames. This note covers
the interface around the globe: Find, the Information card, measuring, menus and dialogs.

## The rule

Put a fact in `Model` when all three are true:

1. The reader chose it, or it follows from what they chose.
2. A second front end would otherwise need its own copy.
3. It can be written down without a window, a font, a clock or a pointer.

Everything else stays native. A front end may show the same state as a window, a dialog, a sidebar or
a page element.

## Inventory

Where each fact lives with this prototype. "Before" is main `0a42d9b`.

| Fact | Before | Now | Remark |
| --- | --- | --- | --- |
| Camera, layers, look, drag mode, units | `Model` | `Model` | |
| Selected place | `Model` | `Model::selection` | |
| Night, measuring, points, names wanted | `Overlays`, each front end | `Model::view` | draft #422 |
| Find open or closed | each Find window | `Model::find.open` | X11 uses it; Classic does not yet |
| Find text and filter | `FindList` in each Find window | `Model::find` | as above |
| Highlighted result | row number in `FindList` | `Model::find.highlighted`, a place | the row is derived |
| What the card is about | implied by the last card shown | `Model::information.subject` | X11 uses it; Classic does not yet |
| Controls list shown | `help_shown_` in each front end | subject `Controls` | X11 uses it; Classic does not yet |
| Information wanted or hidden | always shown | `Model::information.open` | no front end has a control for it yet |
| Size of the globe | `Model` | `Model` | changes only with an accepted `Resize` |
| Results, scrolling, row text | `FindList` | `FindList` | derived; never in the model |
| Text of the card | `Overlays` | `Overlays::information_card()` | derived; never in the model |
| Keyboard focus, caret, double-click timing, window positions | front end | front end | native |
| About, Preferences and Looks windows open | front end | front end | see "Preferences and dialogs" |
| Hover, tooltip, cursor, placed names, scratch buffers | front end, `Overlays` | the same | presentation |
| Time of day, fonts, installed packs | front end | front end | facts from outside |

## Find

`FindSession` holds whether Find is open, its filter, its text (up to 64 printable ASCII characters),
the highlighted place and a revision.

- **Results are derived.** `FindList::follow(session)` searches when the text or the filter differs
  from what it last searched, and otherwise only moves the highlight. There is still one matcher,
  `find_places()`, and one catalog.
- **The highlight is a place, not a row.** `Nothing` means "the best match, whichever it is". The
  selection is separate: moving the highlight never selects.
- **Stale results.** The revision grows with each change of text or filter. `HighlightFound` carries
  the revision the reader was looking at; a highlight on replaced results is ignored.
- **Closing keeps the session**, so opening again shows the same search. Text, filter and highlight
  messages are ignored while Find is closed.
- **Choosing** is still `FindChosen`, which selects and centres. It does not close Find. Classic
  closes it with a second message, `SetShown{Find, false}`; X11 leaves it open.
- The front end's own text field does the editing and sends the whole text.

## Information

`Information` holds whether the pane is wanted, what the card is about (the selected place, a distance
or the controls list), and the two points of that distance.

Hiding the pane and resizing the globe are two events:

1. `SetShown{Information, false}` changes the wish and reports `Effects::information`. The camera,
   generation, refinement and any approved image stay as they are.
2. A front end that gives the globe the freed space allocates first and sends `Resize` only if that
   succeeded. `Resize` starts a new generation, as it does today.

If the allocation fails, step 2 does not happen: the pane is still wanted hidden and the globe keeps
its size. The front end decides what to draw in the space.

Choosing or picking a place while the pane is hidden does not open it. The card is right when it is
opened again.

## Messages and effects

| Message | Effect |
| --- | --- |
| `SetShown{Find, Information or Controls, on or off}` | `find` or `information` |
| `SetFindText`, `SetFindFilter`, `HighlightFound` | `find` |
| `PickResolved`, `FindChosen`, a finished measurement, new units | `information` when the card may differ |

Interface-only messages never set `redraw`, `recompose`, `refine` or `cancel_refinement`.
`test_lifecycle` mixes them into its generated sessions and fails if one touches a frame.

A selection change by any route sets `recompose`, because the country outline and the city pointer
(#394) are both drawn over the frame.

## Tests

`tests/test_workspace.cpp` drives one simulated front end in two styles: a floating Find window with a
fixed globe, and an inline Find with a globe that grows. Both must reach the same places and cards.
It covers the journey (open Find, type, move, choose, hide Information, show it again, clear), empty
results, repeated opening, interrupted input, stale highlights and a refused allocation. It also runs
400 generated sessions, replays each from its trace text, and contains 13 faulty front ends that must
fail. More seeds: `test_workspace ROOT FIRST_SEED COUNT`.

### Traces

New verbs: `show find|information|controls on|off`, `query [TEXT]`, `filter all|countries|cities`
and `highlight REVISION none|country INDEX|place INDEX`. Existing lines mean what they did. An older
build refuses the new verbs in strict mode.

A trace rebuilds the application state. **It is not a complete visual replay:** units have no verb,
the night side follows the clock, and native presentation is not recorded. `INDEX` is a row of the
installed catalog, so a trace is only valid with the catalog it was made with.

## Costs

Compile-only sizes in bytes. "Before" is #422 with the other drafts merged.

| | PowerPC before | PowerPC now | 68k before | 68k now |
| --- | ---: | ---: | ---: | ---: |
| `Model` | 420 | 536 | 406 | 518 |
| `Msg` | 36 | 72 | 32 | 68 |
| `Effects` | 52 | 52 | 44 | 46 |
| `FindList` | 100 | 104 | 98 | 102 |

- **New state:** 116 bytes in `Model` on PowerPC, against the prototype limit of 16 KiB in the
  [navigation contract](entity-navigation-contract.md).
- **Allocation:** none on the Find and Information path (`test_steady_alloc`, host). No frame buffer
  was added.
- **`Msg` doubled** because it can hold the whole Find text. Recorded scripts are arrays of `Msg`, so
  a 10,000-message script takes about 0.7 MB on PowerPC instead of 0.35 MB.
- **Classic release build:** the application's data fork grew by 6 bytes, to 616,548. Classic does not
  use the new state yet and the linker leaves out what is unused, so expect more when it does. Object
  code on PowerPC at `-Os` grew by 720 bytes in `app`, 1,008 in `find` and 976 in `overlays`.
- **Searching:** one search per change of text or filter, as before. Moving the highlight, closing and
  opening again search nothing.
- **Code:** 354 more lines, comments included, in `include` and `src` for the portable part, and 900
  in tests. The X11 candidate then removes 8 more lines than it adds.

These say nothing about speed on a Mac.

**Is it worth it?** For two front ends the code does not get smaller. What it buys is that the rules
for Find and the card are written once and tested without a window, and that a third front end starts
with them. If no third front end or Classic adoption follows, the saving is small.

## The next seams

None of these is implemented here.

| Seam | Assessment |
| --- | --- |
| Navigation and Back | **Next.** Model: a history of at most 32 entries within 2 KiB, each a selection, centre, zoom, heading and roll. Messages: `NavigateRequested`, `Back`, `Forward`. `FindChosen` is the first user. Waits for ADR 0005 and stable references; catalog rows must not become its lasting format. |
| Menu availability and checks | **Small and ready.** `view_item_state()` already derives them from `Model`. Extend it to Find, Information and Copy; add no stored state. |
| Card view models | **Mostly done.** `information_card()` is the one place that maps state to a card. Links inside a card wait for navigation. |
| Preferences and dialogs | **Leave native.** Units are in `Model`; whether a dialog is open matters to no other part. Loading and saving would be an effect and a message, and needs #49. |
| Choosing which names to draw | **The most duplicated code left**, about 75 lines in each front end. It is orchestration, not state: a portable function that takes a text-measuring callback. Changes Classic drawing, so it waits for native evidence. |
| FLTK (#183) | `test_workspace` lists what it must do: send the messages, follow `find` and `information`. Its widgets own editing and focus. Not built here. |
| WebAssembly (#178) | The same messages suit HTML controls: an input element already reports its whole text. Text beyond ASCII must be refused or mapped at the edge. Research only. |

## Order of work

| | Work | Needs |
| --- | --- | --- |
| 1 | The selection rule for `recompose`, wherever #418 and #426 meet | review; must accompany whichever merges second |
| 2 | #417, #418, #421, #419 and #422 | review; the G4 run of `0a42d9b` before the Classic parts |
| 3 | Portable Find and Information state | review; 2 |
| 4 | X11 uses it | 3 |
| 5 | A control to hide Information, on X11 first | a decision on the control and on who gets the space |
| 6 | Classic uses it | 3 and a native run |
| 7 | Menu state for Find and Information | 5 |
| 8 | Navigation and Back | ADR 0005 accepted; stable references |
| 9 | Choosing names in one place | native evidence for Classic; map styling plans |

## Open questions

1. Closing the controls list on X11 now shows the selected place's card again. It used to say that
   nothing was selected while the place was still outlined. Is the new behaviour wanted?
2. Should choosing a Find result open a hidden Information pane? Here it does not.
3. After a refused resize, should the pane stay hidden with unused space, or come back?
4. Does the units setting need a trace verb?
