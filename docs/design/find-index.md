# Find and Index: first slice (#393)

**Status:** merged; first written 2026-12-17. The owner chose these defaults on #393. The final
window placement ([#404](https://github.com/jackwillis/poodle-earth/issues/404)) and the navigation contract stay open. The
[v0.1.6 hardware session](https://github.com/jackwillis/poodle-earth/issues/428#issuecomment-8134629104)
records what was tried on a G4.

## What a reader can do

- **Open Find:** `F` or `/` on X11, Edit > Find... (Command-F) on Classic. It opens a separate
  window; the globe and the Information window stay as they are.
- **Browse:** with nothing typed, the list shows every installed place alphabetically, 177
  country and territory records and 323 cities. A filter row narrows it to countries or cities
  (Tab cycles the filter).
- **Search:** typing filters as you go, ignoring case. Order: the exact name, then names starting
  with the text, then names with a word starting with it ("Kore" finds "North Korea" and
  "South Korea"), then any other match inside a name. Alphabetical within each group.
- **Read a row:** "Mexico - country or territory"; "Mexico City - city, 19.4 N, 99.1 W". Cities
  show coordinates, not a country, because no city-to-country relationship is reviewed data (the
  [navigation contract](entity-navigation-contract.md), #356).
- **No match:** "Nothing in this atlas is called "Madison". It has 177 countries and territories
  and 323 cities." No guess and no nearest-name substitute.
- **Choose** with Return or a double-click: the place is selected, its information card opens,
  and the globe turns north-up onto it at the current zoom. On Classic the choice also hides the
  Find window, which otherwise covers the place at 640x480 and 800x600. Opening Find again shows
  the same search. Highlighting a row, typing, filtering and a search with no match leave it open.
  On X11 the window stays open.

## Interim navigation behaviour and draft ADR 0005

[Draft ADR 0005](../adr/0005-entity-identity-and-navigation.md) separates two things:
- *Selection* never moves the camera.
- *Navigation* moves it and pushes a history entry that Back restores.

Choosing a Find result moves the camera, so in the ADR's terms it is a navigation. The ADR's
history, `EntityRef` and Back do not exist yet (#378).

This slice therefore uses an interim message, `FindChosen{time, selection, anchor}`:
- **What it does:** sets the selection and centres the anchor at the current zoom, as a new
  generation. Nothing is pushed: **there is no Back for a Find**.
- **Where the anchor comes from:** the front end resolves it from its catalog (`find_anchor`)
  and passes it as an owned value, so `update()` does no lookup. That is the ADR's
  resolve-outside-update rule.
- **Selection:** a row index (`Selection`), as `PickResolved` uses today, not a durable
  `EntityRef`.
- **Replay:** the trace form is `found TIME country|place INDEX LAT LON`.

When ADR 0005's history lands, `FindChosen` becomes `NavigateRequested`, and Back covers Find like
any other navigation. Until then a reader who wants the previous view back has Reset View or
their own drag. This note, `include/globe/find.hpp` and the `FindChosen` comment in
`include/globe/app.hpp` say the same, so the interim is not mistaken for the contract.

## Where it lives

- **Portable** (`include/globe/find.hpp`, `src/core/find.cpp`):
  - `find_places` matches with no allocation into the caller's array, keeping the best matches;
  - `FindList` holds the window state both front ends share (query, filter, results, highlight,
    scrolling);
  - `find_row_text` and `find_none_text` build the row and message text;
  - `find_anchor` resolves the centre point.
- **Country anchors:** `Countries::label_anchor()` is the reviewed label point the map labels
  use. For an atlas edition without those anchors, `find_anchor` falls back to the country's
  first boundary point. That keeps the country in view but is not its centre.
- **Session** (prototype, [application state](application-state.md)): `Model::find` can hold the text,
  filter, highlighted place and whether Find is open. `FindList::follow` then derives the results.
- **Native:** `src/platform/x11/find_window.cpp` and `src/platform/os9/find_window.cpp` (class
  `FindPlacesWindow`; the Toolbox already has a `FindWindow`). They only draw and turn events into
  `FindList` calls.

## Open for review

- **Window placement and the workspace ([#404](https://github.com/jackwillis/poodle-earth/issues/404), which replaced #148):** X11 opens Find as a utility window beside the
  toolbar; Classic opens it at the top left below the menu bar. At 640x480 it may cover the globe.
- **The navigation contract (ADR 0005):** history, Back, and whether Find should zoom in to a
  default per kind rather than keep the zoom.
- **Trackball mode:** a Find turns the globe north-up, so it resets the heading. A rotation that
  keeps the heading is not written yet.
- **Matching:** ASCII case only. The installed names are all ASCII; accented names wait on #84.
  There are no aliases: "Tanzania" is found inside its long official name (#282 is that display
  name), and adding aliases would need reviewed data.
- **Native use:** v0.1.6 passed its hardware session on Mac OS 9.2.2 and NetBSD 11.1/macppc
  ([record](https://github.com/jackwillis/poodle-earth/issues/428#issuecomment-8134629104)).
  That session tried choosing a place, Find closing on Classic, and typing at once on X11. It did
  not go through the filters, browsing or the no-match text.
