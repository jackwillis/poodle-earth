# Changelog

Release dates are the dates of publication. Changes in an unpublished candidate
remain under **Unreleased** until the release is published.

## Unreleased

- On X11, the globe and its names are drawn off screen and shown together, so
  the window no longer shows a globe without names between two frames of a drag.
- On X11, Escape and plain `Q` no longer quit. Escape closes Find, hides the controls
  list or stops measuring, one at a time, and otherwise does nothing. Ctrl-Q quits, as do
  the toolbar's Quit button and closing the globe window. Classic keeps Command-Q.
- On X11, `?` shows the controls list instead of opening Find, on any keyboard layout
  that has the character. A letter or arrow pressed with Ctrl, Alt or Super no longer
  acts as the plain key. In Find, no key does with them what it does alone: Alt-Return
  does not choose a place and Ctrl-Escape does not close Find.
- The shores of 44 large lakes are drawn like the coast, among them the Great Lakes, Victoria and Baikal.
- 61 national capitals are added, among them Washington, Athens, Dublin, Stockholm and Canberra. Most appear only close in,
  as Natural Earth ranks them; Find lists them all.
- City dots follow the zoom, as city names already did: a whole globe shows only the largest
  cities, and smaller ones appear closer in. Hidden dots no longer crowd out country names or
  answer a click. Find still lists every city, and the selected city keeps its dot, its pointer
  and first claim on a name at every zoom.
- Which cities appear first follows Natural Earth's ranking instead of population, so a whole globe
  shows Paris, Delhi, New York and Cairo rather than several neighbouring cities in China and India.
- Country names are no longer cut off at 32 a view. Libya, for example, went missing beside empty
  desert because 32 other countries had already been named.
- Country and city names share the globe in one order: 36 leading countries, the 26 first-class
  cities, the other countries, then the other cities. More cities are named on a whole globe.
- The 36 leading countries are left unnamed less often because of a city's dot or another name. Such a
  name looks for a free spot near its usual one, up to 20 pixels up, down and across, that is not nearer
  another country. Japan stays named beside Tokyo.
- A country whose name does not fit is written in a shorter reviewed form, if it has one, before it
  is left out: USA for United States, UK for United Kingdom. During a drag a name can become shorter
  but does not lengthen again until you let go.
- Country and city names and city dots stay on the globe when the grid, the borders or the look
  changes. They used to vanish until the terrain began to refine again.

## 0.1.6 — 2026-12-27

- **Find and Explore.** Find a country or city by name, or browse every place in the atlas: `F` or `/`
  on X11, Edit > Find... (Command-F) on the Classic Mac. Choosing a place
  selects it and centers the globe on it. On X11, Find takes the keyboard when it
  opens, so a name typed at once is not read as globe shortcuts.
- Tanzania is labelled Tanzania rather than "United Republic of Tanzania".
- The city of Madrid is labelled Madrid rather than "Madrid city".
- Berlin replaces the historical East Berlin record in the city pack.
- Twenty-one more large cities, 323 in all: Addis Ababa, Budapest, Buenos Aires,
  Chennai, Delhi, Dhaka, Hong Kong, Jakarta, Kinshasa, Kolkata, Kyiv, Los Angeles,
  Mecca, Montevideo, Montreal, Osaka, Paris, Riyadh, Tehran, Ulaanbaatar and Vienna.
- A city's information card shows its coordinates. A reviewed country's card
  shows its Natural Earth region (five countries so far); other countries keep
  the source note. The city card's source line now says when the city data were
  retrieved, November to December 2026.
- A selected city is marked on the globe by a small orange pointer beside its
  dot, whether it was clicked or chosen in Find. Country names step aside for
  the pointer. Clicking the sea clears the pointer and the city's card, as it
  already did for a country.
- Country and city names appear as soon as refinement starts after a drag,
  rather than when it finishes; the terrain under them may still be coarse.
  Names are placed once per view and redrawn from that placement.
- Dragging against the north or south limit no longer selects the place under
  the pointer on release, or restarts refinement of a finished view. A place
  chosen in Find is no longer replaced by a click made just before it.
- The X11 edition settles in one pass, as the Classic edition does. It no
  longer has built-in half-degree terrain, so coasts and islands look coarser
  when zoomed in. The finer file is in the source archive: run
  `poodle-earth --elevation data/elevation-0.5deg.gelv` from there.
- On X11, a long information-card title wraps onto a second row instead of
  being cut off at the card's edge.
- On the Classic Mac, the information-card heading is set in Helvetica Bold
  (Geneva if Helvetica is missing) instead of the bold system font.
- On the Classic Mac, choosing a place in Find hides the Find window, so the
  place is in view. Opening Find again shows the same search.
- X11: turning on the night side or measuring from the keyboard while a paused
  drag is held no longer shows the half-refined globe. The setting changes at
  once; the globe shows it when the button is released.
- Classic timing builds (not releases) log each launch, settle and quit to a
  file beside the application, and a host command turns the log into a report.
- Country names now follow the moving globe during an active drag, chosen
  afresh every fourth frame; between choices the names already shown move with
  the globe. City names return when refinement is visible after release.
  X11 stats and Classic timing builds report drag-label work.
- Classic timing builds (not releases) log each drag's frame times and the
  work of its country names, and a replayed trace can turn country names on or
  off to compare the two.
- On Classic Mac OS, uncovering the globe during a held drag restores the
  retained image. Overlay changes can wait for the next globe presentation.
- X11: choosing a country in Find no longer flashes the new country's outline
  over the old view before the globe turns.
- On Classic Mac OS, a thin line no longer crosses the bottom of the globe after
  the window is uncovered, activated or deactivated.
- On Classic Mac OS, choosing a country in Find no longer shows the new country's
  outline over the old view before the globe turns.

## 0.1.5 — 2026-12-15

- **One Disc, Many Systems.** A single burnable hybrid HFS/ISO 9660 CD image
  brings together the Classic Mac (PowerPC), Linux x86-64, NetBSD 11.1/amd64,
  and NetBSD 11.1/macppc editions. Standalone downloads remain available.
- The globe keeps its current frame and continues any refinement when you zoom
  against a limit, align an already north-up view, or switch drag modes.
- Tokyo and Cali each appear once: the city pack no longer includes a second
  Wikidata item for each of them (302 cities).
- A country name that steps aside to clear a city dot now moves at most
  12 pixels from its anchor, and is left out if no such step is clear.
  Previously a wide name could move about 40 pixels, over the sea or a
  neighbouring country.

[Multi-system CD image](https://github.com/jackwillis/poodle-earth/releases/download/v0.1.5/PoodleEarth-0.1.5-adc7b35-OneDisc-rebuilt.iso) ·
[Release notes and standalone downloads](https://github.com/jackwillis/poodle-earth/releases/tag/v0.1.5) ·
[SHA-256 checksums](https://github.com/jackwillis/poodle-earth/releases/download/v0.1.5/SHA256SUMS)

## 0.1.4 — 2026-12-05

- A real Linux/X11 window is now checked in CI: the border command must change
  independently sampled map features, with captured evidence and deliberate
  regression controls. Existing C++ tests and low-level trace replay remain.
- X11 information cards and controls use the shared font roles, and unlabeled
  city dots can show a hover name.
- Selection is recorded in the application model and replayed. Aborted
  refinement cannot publish a completed frame; country highlights reuse scratch
  storage. Empty trace views are rejected before copying.
- Optional GCC host line/branch coverage reports support investigation without
  adding a percentage threshold or release gate.
- X11 keeps the current globe and rendering work usable when resize buffer
  allocation fails, and accepts a later resize when memory is available.

[Release v0.1.4](https://github.com/jackwillis/poodle-earth/releases/tag/v0.1.4) ·
[Release notes](docs/release-notes-0.1.4.md)

## 0.1.3 — 2026-11-27

- City names appear on the settled globe, with more names at closer zoom. Country
  labels move to avoid city dots.
- Added Linux x86-64 and NetBSD 11.1 amd64 and macppc X11 downloads.
- The Classic hybrid CD carries the same source archive in its HFS and ISO 9660
  views.

[Release v0.1.3](https://github.com/jackwillis/poodle-earth/releases/tag/v0.1.3) ·
[Release notes](docs/release-notes-0.1.3.md)

## 0.1.2 — 2026-11-21

- Country names appear on the settled globe. Toggle them through
  **View → Country Names** on Classic Mac OS or the F2 tools window on X11.
- Labels use installed system fonts and country-specific Natural Earth positions.
  No fonts or network data are bundled for this feature.

[Release notes](docs/release-notes-0.1.2.md)

## 0.1.1 — 2026-11-19

- Added a map scale, north-following compass and in-app controls help.
- Added a warning when an enlarged Classic window exceeds available application
  memory.
- Removed the AppearanceLib dependency from hand cursors, improving startup
  compatibility with older PowerPC Mac OS releases.
- Added a hybrid HFS/ISO CD image alongside the StuffIt download.
- Launched the project website with screenshots and installation instructions.

[Release v0.1.1](https://github.com/jackwillis/poodle-earth/releases/tag/v0.1.1) ·
[Release notes](docs/release-notes-0.1.1.md)

## 0.1.0 — 2026-11-13

- Initial public preview of the offline PowerPC Classic Mac OS globe.
- Added globe rotation and zoom, Map and Relief views, country and city selection,
  information cards, night shading and distance measurement.
- Distributed the Classic application as a StuffIt archive with matching source
  and checksums.

[Release v0.1.0](https://github.com/jackwillis/poodle-earth/releases/tag/v0.1.0) ·
[Release notes](docs/release-notes-0.1.md)
