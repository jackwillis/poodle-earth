# Back and history: an implementation plan

Status: a plan for review, 2026-12-25, for [#378](https://github.com/jackwillis/poodle-earth/issues/378).
Nothing here is implemented. [ADR 0005](../adr/0005-entity-identity-and-navigation.md) is still a draft,
and this plan neither accepts nor changes it. Where the plan departs from the draft, it says so.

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

1. Only a navigation makes an entry. Clicking a place, dragging, zooming, resetting and hiding the
   sidebar do not.
2. Before leaving an entry, by a new navigation or by Back or Forward, it is overwritten with the view
   and selection of that moment. So Back returns to what the reader last saw there.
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

### Where it departs from draft ADR 0005

| The draft | This slice | Why it is safe |
| --- | --- | --- |
| Entries hold a stable `EntityRef`. | Entries hold today's `Selection`, a catalog row. | The history ends with the program and the catalog cannot change while it runs. It must never be saved, and packs that can be unloaded need `EntityRef` first. |
| Navigation asks a resolver and waits for `EntityResolved`. | The front end resolves the place before it sends `FindChosen`, as it does now. | The catalog is built in and the lookup is immediate. It also avoids the nine-token trace line that the experiment needed; traces allow six. |

Both can be replaced later without changing what the reader sees. They need Jack's agreement, because
they put a reduced form of a draft decision into the program.

## Tests

- **Journey:** two Find choices, Back, Back, Forward; then Back and a third choice, which drops the entry
  ahead.
- **Rules:** one test for each rule above, including selecting without navigating before Back.
- **Views:** both poles, the date line, a rolled trackball view, and a resize between two steps. The
  restored view must pass `same_orientation()`.
- **Generated sessions:** history messages join `test_workspace` and `test_lifecycle`. After each, the
  shown card and picture must belong to the current entry, and a replay must rebuild the same history.
- **Deliberate faults:** forgetting to overwrite the entry being left, keeping the entries ahead, saving
  the zoom in pixels, dropping the roll, moving past an end, and making an entry for a click.
- **Allocation:** none in `update()`.

## Order of work

1. Jack decides the questions below, and whether ADR 0005 is amended for the two departures.
2. Portable history and tests, no front end. The core has `center_of()` but nothing that reads a heading
   back from a camera; that function comes first, with its own tests.
3. X11: keys and toolbar buttons.
4. Classic: menu items, after the G4 run of `0a42d9b` and Classic's adoption of the shared state.
5. Country, region and city links in cards, when there is reviewed data for them (#137, #379).
6. `EntityRef` in place of rows, before anything is saved or any pack can be unloaded.

## Questions for Jack

1. Is a history that lasts only as long as the program, using today's catalog rows, acceptable before
   ADR 0005 is accepted in full? Recommended: yes.
2. Should Reset View make an entry, so that Back undoes it? The draft ADR does not say. Recommended: no
   at first; it is a view command, like zooming.
3. Which keys? Recommended on X11: Alt-Left and Alt-Right, with Backspace for Back. Classic:
   Command-[ and Command-].
