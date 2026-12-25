# Back and history: an implementation plan

Status: a plan for review, 2026-12-25, for [#378](https://github.com/jackwillis/poodle-earth/issues/378).
Nothing here is implemented, and it stays a proposal until its history rules have been reviewed. Jack
settled the first questions on 2026-12-25 (see [Decisions](#decisions)).
[ADR 0005](../adr/0005-entity-identity-and-navigation.md) is still a draft, and this plan neither accepts
nor changes it. Where the plan departs from the draft, it says so.

## What a reader gets

Choose Mexico City in Find, then Tokyo, then press Back: the globe shows Mexico City again, selected,
at the zoom and turn it had. Forward returns to Tokyo. The first Back after opening the program returns
to where the reader was before the first Find.

## What is already known

- `FindChosen` is the one navigation today. It selects, centres and starts a new view, with no way back.
- The navigation experiment ([#312](https://github.com/jackwillis/poodle-earth/issues/312)) kept 32
  entries, restored views across the date line, at both poles and with roll, evicted the oldest entry,
  dropped the forward branch after a new navigation, and replayed exactly. It was host-only research on
  invented places; its code is not in the tree.
- A history of 32 entries takes 1,288 bytes on PowerPC and 1,218 on 68k, measured by compiling. The
  contract allows 2 KiB. `Model` would grow from 536 to 1,824 bytes on PowerPC. The programs keep one
  `Model` and do not copy it. This is a size, not a measurement of speed.

## The smallest useful slice: Back for Find

| Part | Proposal |
| --- | --- |
| Entry | selection; centre, heading and `radius / shorter side` as doubles. 40 bytes. No `Camera`, no viewport. |
| State | `Model::history`: 32 entries, a count and a cursor. In memory only. |
| Message | `HistoryMoved{time, back or forward}`. It says what the reader asked, so an end of the history is a no-op in `update()`. |
| Trace | `history TIME back` and `history TIME forward`. Existing lines keep their form. |
| Effects | none new. The camera change gives `redraw`, the selection gives `recompose` and `information`. |
| Menus and buttons | `can_go_back(model)` and `can_go_forward(model)`, derived. |

### Rules

These follow ADR 0005 unless marked.

1. Only a navigation to a destination makes an entry. Clicking a place, dragging, zooming, Reset View
   and hiding the sidebar do not. Back is not a general undo for moving the globe.
2. Before leaving an entry, by a new navigation or by Back or Forward, it is overwritten with the view
   and selection of that moment. So Back returns to what the reader last saw there. Back after Reset
   View goes to the destination before; Forward then returns to the reset view.
3. A new navigation after Back drops the entries ahead. When the history is full the oldest one goes.
4. A navigation to the same place, turn and zoom makes no entry.
5. Back restores the stored view. It does not look the place up again.
6. The stored zoom is relative to the window, and is limited again when restored. Hiding the sidebar
   between two steps is therefore harmless.
7. Back shows the card of the restored selection. It puts away the controls list and replaces a distance
   card, as choosing a place does. *(Not in the ADR.)*
8. Back does not change Find, night, names, measuring, units, or whether the sidebar is open.
   *(Not in the ADR.)*
9. A click still waiting for a possible double click is dropped, as `FindChosen` does today.

### Two departures from draft ADR 0005

Jack approved a history for the session only, in principle, on 2026-12-25. That does not accept the ADR.
These are the two places where this slice would do something else than the draft says.

**1. An entry holds a catalog row, not an `EntityRef`.** The draft wants a stable reference that outlives
a pack. This slice stores today's `Selection`: a kind and a row of the installed catalog.

A row means the same place for the whole session because:

- Both front ends read the country and city catalogs once, in their constructors, from data compiled into
  the program, and never replace them. No message can change them.
- The history is part of `Model` and ends with the program. It starts empty.

The slice must keep that true:

- The history is never written anywhere: no file, no preference, no trace line. `history TIME back` names
  no row. (`found` and `picked` lines already hold rows, so a trace fits only the catalog it was made with.)
- Anything that could replace a catalog while the program runs must first bring `EntityRef`. A catalog
  chosen at startup, as in the Classic startup atlas draft (#181), must be in place before the first message.
- `update()` cannot check a row, because it does not see the catalogs. The card, the city mark and the
  country outline check it themselves today and show nothing for a row out of range. The slice adds a test
  that keeps it so.

**2. There is no resolver round trip.** The draft has `NavigateRequested`, an effect, and then
`EntityResolved` with a token. Here the front end looks the place up and sends `FindChosen` with its
position, as it does now. The catalogs are in memory and the lookup is immediate, so nothing can be
pending, late or stale. A trace line for `EntityResolved` would also need nine tokens; traces allow six.
A catalog that must be loaded first ends this departure.

Both can be replaced later without changing what the reader sees. Rules 7 and 8 above are additions, not
departures: the draft does not cover them.

### Keys and menus

| | Back | Forward |
| --- | --- | --- |
| X11 | Alt-Left | Alt-Right |
| Classic | Command-[ | Command-] |

- **Backspace is deferred.** In Find it deletes a character.
- **X11 does not read modifiers yet.** `on_key()` looks only at the key, so Alt-Left turns the globe today.
  The slice must test for Alt before the arrow commands, leave plain arrows as they are, and decide what
  the keys do while the Find window has the keyboard. Some window managers may keep Alt-Left for
  themselves, so the toolbar buttons are needed too.
- **Menu commands come later**, dimmed by `can_go_back()` and `can_go_forward()`.

## Tests

- **Journey:** two Find choices, Back, Back, Forward; then Back and a third choice, which drops the entry
  ahead.
- **Rules:** one test for each rule above, including selecting without navigating before Back.
- **Views:** both poles, the date line, a rolled trackball view, and a resize between two steps. The
  restored view must pass `same_orientation()`.
- **Generated sessions:** history messages join `test_workspace` and `test_lifecycle`. After each, the
  shown card and picture must belong to the current entry, and a replay must rebuild the same history.
- **Deliberate faults:** forgetting to overwrite the entry being left, keeping the entries ahead, saving
  the zoom in pixels, dropping the roll, moving past an end, and making an entry for a click or for
  Reset View.
- **Rows:** the mark and the card for a row outside the catalog, and no way to write a history out.
- **Keys:** Alt-Left and plain Left on X11, with the globe and with Find in front.
- **Allocation:** none in `update()`.

## Order of work

1. Review of the rules and the two departures above. Nothing is written before that.
2. Portable history and tests, no front end. The core has `center_of()` but nothing that reads a heading
   back from a camera; that function comes first, with its own tests.
3. X11: keys and toolbar buttons.
4. Classic: Command-[ and Command-], then menu items, after the G4 run of `0a42d9b` and Classic's
   adoption of the shared state.
5. Country, region and city links in cards, when there is reviewed data for them (#137, #379).
6. `EntityRef` in place of rows, before anything is saved or any pack can be unloaded.

## Decisions

Jack, 2026-12-25:

- A history that lasts for the session is approved in principle, with catalog rows, as long as they stay
  valid for the whole session. Rows are never saved. The two departures are documented before anything is
  implemented. This does not accept ADR 0005 as a whole.
- Reset View makes no entry at first.
- The keys are those above, without Backspace. Navigation should eventually be in the menus as well.

## For the reviewer

1. Is overwriting the entry being left (rule 2) what a reader expects after wandering far from it?
2. Selecting a place and then pressing Back loses that selection unless Forward is used. Is that right?
3. Should the view before the first Find be an entry, as proposed, when nothing was selected in it?
