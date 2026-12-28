# Application state: one atlas, several native interfaces

Status: a prototype and a proposal, 2026-12-25, for
[#114](https://github.com/jackwillis/poodle-earth/issues/114) and
[#256](https://github.com/jackwillis/poodle-earth/issues/256). Jack chose the direction on 2026-12-25:
what the reader means moves into `Model` step by step. The code described here is not on `main`, no
release needs it, and nothing here accepts or changes an ADR.

The drafts form one stack, and each step needs the one before it:

| Draft | Moves |
| --- | --- |
| #418 | what is obsolete, and what must be shown again, into `Effects` |
| #422 | night, measuring and names wanted into `Model::view`; contains #419 (Classic acts on the effects) and #420 (the controller map) |
| #432 | Find and Information into `Model`; no front end changes |
| #433 | X11 uses it |
| #435 | X11 hides and shows Information (#404) |

Everything from #422 on changes Classic code, so it waits for the G4 run of `0a42d9b`. #431 was a
rehearsal of these merges and is kept as evidence only.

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
| Controls list shown | `help_shown_` in each front end | `Model::information.controls`, over the card | X11 uses it; Classic does not yet |
| Information wanted | always | `Model::information.open` | X11: the I key and a toolbar button |
| Information on screen | always | `Model::information.shown` | what the front end carried out |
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

`Information` holds what the card is about (the selected place or a distance, with the two points of
that distance), whether the controls list lies over it, and the layout.

**The card.** Its identity is `subject`, never its text. The controls list covers the card and does not
replace it: putting the list away shows the same card again, a distance included. A change of units
rewrites a distance card and leaves a place's card alone.

**The layout** has a requested and an accepted state:

1. `SetShown{Information, false}` changes `open`, the request, and reports `Effects::information`. The
   camera, generation, refinement and any approved image stay as they are.
2. The front end gets the buffers for the wider globe. If it has them, it changes its window, sends
   `InformationSettled{request, wanted, accepted}`, which changes `shown`, and then `Resize`, which
   starts a new generation as it does today.
3. If it does not, it changes nothing and sends the same message as a refusal. `open` goes back to
   `shown`. The reader sees the old layout, the control says so, and they can ask again.

The answer carries the number of the request it is about, `Information::request` when the front end
began. The wanted layout alone does not name it: hide, show, hide asks for the same thing twice. A
refusal of an older request is ignored. A layout that was carried out is always recorded, and asks for
another one if the reader has changed their mind.

**On X11** the pane is the whole sidebar: looks, units and Information. The window keeps its size and
the globe takes the columns. The selection stays marked on the globe. At the opening zoom of a 640x480
globe the disc does not grow, because the window's height limits it; the gain is map at the sides and
room to zoom in. Reopening in a window too narrow for both is refused.

Hiding the sidebar hides the look and unit controls and changes neither setting. Opened again, they show
and act on the settings in force, including any changed meanwhile (`test_x11_resize`).

**Who opens the pane.** Only the reader. Choosing or picking a place while it is hidden does not open
it; the card is right when it is opened again. Asking for the controls list does open it, because the
list has no other place. Hiding the pane puts the list away.

## Messages and effects

| Message | Effect |
| --- | --- |
| `SetShown{Find, Information or Controls, on or off}` | `find` or `information` |
| `InformationSettled` | `information` when the layout wanted or the control's state changed |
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
400 generated sessions, replays each from its trace text, and contains 16 faulty front ends that must
fail. More seeds: `test_workspace ROOT FIRST_SEED COUNT`.

### Traces

New verbs: `show find|information|controls on|off`,
`settled information REQUEST on|off accepted|refused`, `query [TEXT]`, `filter all|countries|cities`
and `highlight REVISION none|country INDEX|place INDEX`. Existing lines mean what they did. An older
build refuses the new verbs in strict mode.

A trace rebuilds the application state. **It is not a complete visual replay:** units have no verb,
the night side follows the clock, and native presentation is not recorded. `INDEX` is a row of the
installed catalog, so a trace is only valid with the catalog it was made with.

## Costs

### Size

Compile-only, in bytes. "Before" is #422. A size says how much memory something takes, not how fast it
runs.

| | PowerPC before | PowerPC now | 68k before | 68k now |
| --- | ---: | ---: | ---: | ---: |
| `Model` | 420 | 536 | 406 | 520 |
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
  code on PowerPC at `-Os` grew by 832 bytes in `app`, 1,008 in `find` and 976 in `overlays`.
- **Searching:** one search per change of text or filter, as before. Moving the highlight, closing and
  opening again search nothing.
- **Code:** 396 more lines, comments included, in `include` and `src` for the portable part, and 1,002
  in tests. The X11 candidate then removes 8 more lines than it adds.

### Speed

Not measured. No Mac has run this code. Before Classic adopts it, a G4 run should compare the time from
a key press in Find to the redrawn list, and the longest event-loop turn, with and without the change.
Host times and emulator times do not answer that.

### Value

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
| 5 | A control to hide Information, on X11 first | 4; drafted. Classic follows with 6 |
| 6 | Classic uses it | 3 and a native run |
| 7 | Menu state for Find and Information | 5 |
| 8 | Navigation and Back | ADR 0005 accepted; stable references |
| 9 | Choosing names in one place | native evidence for Classic; map styling plans |

## Decisions

Jack, 2026-12-25:

- Closing the controls list shows the card that was there, and a selected place's card stays distinct
  from a measurement card.
- The reader's choice to hide Information is kept. Choosing a Find result does not open the pane.
- If hiding or showing Information needs a resize that cannot be done, the accepted layout stays. The
  requested and the accepted layout are separate facts.
- Map looks belong in the sidebar. Map, Relief and later map styles are ways to explore the atlas, not
  application preferences. Hiding the sidebar may hide the look and unit controls. Classic should move
  the same way later (#404); no wider Classic redesign is planned at this stage.

## Open questions

1. When Find becomes part of the sidebar, does opening Find show the sidebar?
2. Is it right that asking for the controls list opens a hidden pane, and that it then stays open?
3. Does the units setting need a trace verb?
