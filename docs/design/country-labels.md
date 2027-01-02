# Country and city names on the globe

This page covers where country anchor points come from, how they are packaged, the v0.1.2 native
acceptance, and which cities appear at each zoom. It was written when names appeared only on
settled frames. Names now appear from the first Refine frame, and country names also follow a drag.
The [compositing order](../architecture.md#compositing-order) describes the current behavior.

The pinned Natural Earth 110m country archive used for GPOL already contains
editorial label points and ranks. The builder keeps a point if it falls in an
exterior and outside its holes. Otherwise it samples the largest part and picks
the interior sample with the greatest approximate boundary clearance, scaling
longitude by the cosine of the part's midlatitude. The 24 × 24 grid is a
bounded fallback for this edition. Lower Natural Earth LABELRANK values place
first, with GPOL order as the tie-breaker.

This edition uses one anchor per country and a fixed screen-size font. Names
can cross country borders, and crowded views may suppress smaller countries.
A large country can remain visible after its sole label point passes behind
the limb. Russia, China, Australia, the United States, Brazil and Canada are
the most likely candidates for additional anchors. Canada, the Philippines,
the Bahamas and the United Kingdom also warrant a visual review of anchor
placement. The fallback uses a local planar approximation and maximizes
clearance only among sampled points. It can favor a different island from the
editorial point if the latter lies offshore in the 110m geometry.

## Packaging and presentation

The compiled table costs 2,124 bytes for 177 twelve-byte entries. A densely
packed little-endian sidecar with the same coordinates and one-byte ranks could
use 1,593 bytes plus header and checksum. The generated table saves the
reader and a separate artifact, in exchange for roughly half a KiB of data
padding. It holds no duplicate names. The expected CRC covers the complete GPOL
header fields and payload, including its name bytes and record order, and the
runtime also checks the count. The GPOL reader verifies its checksum and
structure before creating a view. An invalid GPOL or a valid GPOL with a
different checksum gets no labels. Regenerate both outputs together:

```sh
python3 tools/country-builder/build_countries.py "$PINNED_COUNTRY_ZIP" /tmp/countries.gpol --labels src/data/country_anchors.inc
cmp /tmp/countries.gpol data/countries.gpol
```

The Classic View menu and X11 tools window (F2) both offer **Country Names**.
Labels default on when the edition and font are available. Classic tries
Helvetica, then Geneva at 10 points (Geneva replaced Palatino with the #219 convention); if neither family resolves, Country Names
is unchecked and disabled and no labels draw. A valid edition-bound anchor table
is also required. X11 tries the 12-pixel ISO-8859-1 Helvetica medium XLFD, then
the server's `fixed` font. If both fail, no labels draw and the tools toggle is
omitted. Neither frontend substitutes another font. Broader font roles and any
new fallback fonts remain in #61.
Both draw directly over a settled presentation using #36's placer. Pixel
verification in X11 disables the text overlay. Each front end allocates
candidate storage once at startup (about 6–7 KiB on 32-bit Classic, 8.3 KiB on
64-bit X11). The draw uses a 32-entry output array and the placer's 256-entry
index array, about 1.5 KiB total on the stack before call overhead. Native font
cache and Toolbox/X server allocations are platform-dependent.

## v0.1.2 acceptance and limitations — 2026-11-20

The owner ran PR #185 at `b7aa82a587dbc3a38c1ed8af3411b0d516db068e`
on the Power Mac G4 under bare Mac OS 9 on November 19. The timing-title
MacBinary was 592,512 bytes, SHA-256
`d5f9a7a48c41809406dceec1ab795190d6bf604e3faec6d6c26c0647fd652d3c`.
The owner accepted the appearance and anchor placement and reported no
perceptible slowdown. This is qualitative native evidence for that revision;
no numerical E1 comparison was collected. The owner waived that comparison
and the Palatino-only/neither-family font-removal checks for v0.1.2.

The November 20 release-scope decision preserves Helvetica first with
Palatino fallback. #218 is superseded; broader #61 typography stays in v0.2.
Actual Classic glyph ink and shadow bounds, including Palatino overhangs,
remain unverified and are an accepted, documented limitation for this patch.
Host metrics tests and cross-compilation do not establish those bounds.
Integration validation is recorded separately on PR #185 and #119; it does
not imply a new native run or invalidate the accepted historical result.
See the [owner acceptance report](https://github.com/jackwillis/poodle-earth/issues/119#issuecomment-7028370658)
and [release-scope resolution](https://github.com/jackwillis/poodle-earth/issues/119#issuecomment-7058237691).

## Original E1 owner-run Power Mac G4 procedure (historical)

The procedure below is retained for provenance, not as an additional v0.1.2
gate. Its numerical and font-removal steps were waived as recorded above.

1. Build a distinct PowerPC Classic app with `-DGLOBE_TIMING_TITLE=ON` and
   record its commit, binary size, OS version, screen depth, window size,
   assigned application partition and whether the run is cold or warm.
2. Pick a repeatable reset view, then repeat the same drag and zoom sequences
   with **View → Country Names** off and on. Use the same view, look, overlays
   and window dimensions for every pair. Alternate run order.
3. For each run, record elapsed time from input to the first useful frame and
   to the final presented frame. A video recording provides both timestamps.
   Record the title's settle, copy and maximum-turn timings and its `names`
   count for each matched refinement. Capture the final frame from each run.
4. Record peak allocation using a memory monitor or allocation instrumentation
   if available. Record the assigned partition separately and mark peak
   allocation unavailable if the tool only reports the partition.
5. Check whether labels disappear during dragging and zooming, return on
   settle, survive window uncover and resize, and immediately clear when
   disabled. Compare input lag and UI responsiveness across repeated pairs.

6. Verify the menu with Helvetica available, with only Palatino available, and
   with neither installed: the last case must be disabled and unchecked. Also
   verify labels are unavailable on an edition/anchor mismatch.
7. Keep the Classic painted-bounds question open: compare actual glyph ink and
   the one-pixel shadow against the TextWidth/FontInfo placement rectangle,
   especially Palatino overhangs, adjacent labels and the globe limb. Record
   clipping or collisions rather than treating host synthetic metrics as proof.
8. E1 starts with one native label against the same settled frame without it;
   separately record the normal capped overlay. Review E2 anchor quality for
   island, multipart and crescent countries (including the cases above).

The historical procedure does not establish numerical timings or actual painted
bounds; use the acceptance and limitations record above for v0.1.2 status.

## City names (#219)

**View → City Names** (Classic) and the X11 tools window's second toggle draw city names beside
their dots on settled frames. Country names are bold and city names plain,
both in the same family (X11 uses the bold Helvetica XLFD when the server has it). Country names
also duck the city dots: a centred label that would cover a dot tries one step up, down, right or
left, in that order, and is omitted if no step fits clear of dots and other labels. A step is half
the label's size plus four pixels, at most 12 pixels (`kMaxLabelShift`, owner choice on #38,
2026-12-07). Before the cap, a wide name could step about 40 pixels and land over the sea or a
neighbouring country. The cap limits how far a name strays from its anchor; it does not keep the
name inside its country. Cities are placed by
the same placer in a second call that treats the country labels as already taken, so a city never
covers a country name. A city label sits four pixels right of its dot and keeps two pixels from
every other label.

**Order and shorter names (#38, #342).** Names claim their space in one sweep: the leading countries
(Natural Earth LABELRANK 2, 36 of them), the first-class cities (26 in the present pack), the other
countries by rank, then the other cities. There are no weights. The inputs are the rank limit and the
names in `data/country-map-names.json`, and the city classes in `data/city-classes.json`.
`place_map_names` (`include/globe/map_names.hpp`) decides the order for both front ends.

- A country whose ordinary name fits neither at its anchor nor one step aside is tried in its reviewed
  shorter forms, longest first, before the sweep goes on. `PlacedLabel::form` says which was placed,
  and the front end draws that one. Nothing is abbreviated by rule.
- A held drag draws no city names but keeps the first-class cities' space free. Its first frame has the
  country names of the settled view. After that a name may become shorter but not longer until release
  (`hold_name_forms`), so it cannot switch back and forth.
- A settled view depends only on its own camera, window, fonts, name settings and selected city, never
  on the drag before it.
- The map name is not the name on the card, in Find or under the pointer; those use the pack's name.

A leading country steps farther aside than other names before it is left out (owner, 2027-01-02, #38). It
also steps away from other names, and looks in eight directions up to 20 pixels each way
(`kLeadingLabelShift`) for a spot nearer its own label point than any other country's. Only when there is
none does it take one of the four usual steps, which have no such rule. The 12-pixel limit holds for every
other name. Without the rule Spain came to stand on Morocco and Italy on Switzerland.
Over 5,376 views (four window sizes, seven zooms, X11 Helvetica, the same cities) leading names missing where
they would fit alone on the globe went from 3,377 to 1,413 of 34,119, Japan from 282 to 1. Names whose middle
lies in another country stayed level, 420 and 419. Most that remain are Belgium, Germany, Italy and Spain on a
small globe, where too many names meet.

**Experiment, off by default: names by turns** (#38). `--name-turns 1:1` (on Mac OS 9 the CMake setting
`GLOBE_NAME_TURNS=1,1,0`) names the leading countries as usual, then one country, one city, and so on, best
ranked first. `1:1:all` has the leading countries take turns too. The countries that do not lead then also look
for a free spot up to 20 pixels away, four pixels clear of other names: on their own land, or on open water
reached straight from their own coast, so that Lesotho is not named at sea. Over the same 5,376 views:

| | Countries a view | Cities a view | Names whose middle is in another country | Mean time to place, host |
| --- | --- | --- | --- | --- |
| Default | 21.05 | 5.08 | 3,768 | 0.02 ms |
| `1:1` | 21.90 | 5.17 | 419 | 0.17 ms |
| `1:1:all` | 21.58 | 6.04 | 387 | 0.19 ms |

With `all`, 2,049 leading names are missing instead of 1,413. The time on a Mac is not measured;
[a model](../perf/name-turns-model-2027-01-02.md) predicts 6 to 18 ms for one choice on the G4. A held drag chooses
names every fourth frame and would pay it there.

Known gap: a leading country's name can keep a first-class city unnamed, its own capital included; the
dot stays.

The pointer at a selected city (#394) counts as one more box that country names duck, so choosing a
city can move or drop the name that would cover it. City names do not avoid it, which leaves some
known limits in crowded places. A neighbour's name can cover part of the pointer: "Beijing" lies
over Seoul's on a whole globe in an 800 by 600 window. And when the selected city has no name at
this zoom, a neighbour's name can stand right beside the pointer, as "Mumbai" does for Thane. The
pointer can also cover the dot of a city a few pixels above the selected one. During a drag, on the
frames between two selections, a country name moving with the globe can pass over the pointer until
the next selection. The card names the selected city.

Which cities appear depends on zoom. GPLC v2 stores a tier per city, 0 to 3, taken from Natural
Earth's ranking (see [place-format.md](../place-format.md)). The dot and its click target follow the same rule.
`max_place_tier` takes the radius as a fraction of the shorter window side: under 0.8 only tier 0,
under 1.4 up to tier 1, under 2.6 up to tier 2, then all four. A whole globe is about 0.4, so it
names only the largest cities. The thresholds are first guesses for the owner to judge on the G4.

`select_place_labels` passes the placer only cities whose dot is in the window on the near side of the globe. The
placer takes at most 256. If more qualify, larger cities (lower tiers) stay first, then the cities nearest the
middle of the view, then the lower Wikidata number; the function returns how many it left out. The 323-city pack
never reaches the limit. A selected city's dot and pointer do not go through this list. Among cities of one tier
that compete for the same space, the placer still prefers the earlier pack row.

Font theme (owner direction, 2026-11-19): terrain (physical features such as oceans and lakes) in
Palatino, human (political features: countries and cities) in Helvetica. Cities and countries share
the Helvetica-then-Geneva lookup; large cities (tiers 0 and 1) draw at 10 points and the rest at 9
(X11 uses a 10-pixel face when the server has one); water labels and per-role fonts remain with #61.

Storage: a second candidate vector (all 304 cities, about 14 KiB on 32-bit Classic) and one
reserved per-frame selection vector of up to 256 candidates (about 12 KiB), allocated once at
startup; plus one more 32-entry output array on the stack. The timing title adds `cities N`.
Native timing and appearance are unmeasured.

### Wrapping long names (#219)

A name wider than its candidate's `max_width` (80 pixels for countries, 64 for cities; owner
direction 2026-11-19, first guesses) wraps at spaces into at most three lines, in the core
(`wrap` in `src/render/label_layout.cpp`, using the platform's own measure). A line takes words
while it fits; a single word wider than the limit stays whole; the last line takes the remainder.
The placer sees one box (widest line by number of lines) so overlap, ducking and limb clipping are
unchanged. Countries centre each line; cities beside a dot align left. `label_runs` turns a placed
label into the runs to draw. Labels placed in one frame now share one heap array of 96 entries per
front end instead of stack arrays, since a wrapped placement is larger (about 44 bytes on 32-bit).
