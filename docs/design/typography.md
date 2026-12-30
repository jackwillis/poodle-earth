# Typography direction: Helvetica and Palatino

**Status:** the pairing and the "system fonts only" rule are the owner's decisions (2026-11-07).
Everything else in this note is a proposal for experiment, marked as such. Written from the ChatGPT
interagent brief of the same day; research and mockups by a Claude cloud session. Nothing here
changes code, data formats or fonts in the tree.

**One line:** a late-classic Macintosh interface around a readable, traditional atlas. Helvetica is
the Macintosh application (clear, functional); Palatino is the atlas (warm, editorial, cartographic).

## Owner-endorsed versus proposed

| Decided by the owner | Still proposed |
| --- | --- |
| Helvetica and Palatino are Globe's typographic foundation on Classic Mac OS 9 | Which element gets which font, size, style and fallback |
| Use the fonts the system already has, honestly, and bundle no font data, to save bytes, memory and draw time | How map labels are laid out and drawn over the frame (below) |
| Unix (NetBSD/X11) may use a different font stack | What the Unix stack is |

Choosing system fonts also settles the licensing question: nothing is embedded or redistributed
(see Licensing).

## Three text surfaces

| Surface | Drawn by | Font source | Notes |
| --- | --- | --- | --- |
| A. Classic Mac chrome: menus, palette, info card, dialogs | Toolbox / QuickDraw | Fonts installed on the user's Mac | Must cope with a missing font |
| B. X11 chrome: toolbar, palette, info window | X11 (core fonts today) | Fonts on the Unix machine | Own stack; no need to match OS 9 |
| C. Map labels over the globe | The platform's text calls, on the shown frame | The same system fonts as A or B | Layout in the core, drawing per platform |

## Convention v1 (proposal, #219; owner direction 2026-11-19)

**Terrain versus human.** Physical features (the sea, lakes, land forms) are set in Palatino. Human,
political features (countries, cities, capitals) are set in Helvetica. Interface text is Helvetica.
This replaces the earlier "serif for areas, sans for points" rule, which is kept in git history.

### Principles

Drawn from general cartographic practice (see Cartographic conventions below; Imhof's *Positioning
names on maps* is the reference to read next, and I have not read it directly):

1. **Few variables, each with one meaning.** Family says physical or political. Weight says
   importance. Italic means water. Size ranks features within a class. Labels of neighbouring
   classes differ in at least two visible ways, so bold against regular at 10 points is never the
   only cue.
2. **Legibility first.** Horizontal text only; a one pixel halo (white shadow) on every label; no
   labels while the globe moves; no label covers a marker.
3. **Use installed sizes.** 9, 10 or 12 points, never scaled bitmaps. Every role has a fallback
   font; if none resolves, that label layer is disabled and unchecked.
4. **Placement follows meaning.** Area names are centred on their area and may move off a point
   marker. Point names sit to the right of their dot. A higher-ranked label wins any clash, and a
   lower-ranked one is dropped, never squeezed.

### Roles

| Element | Surface | Font and style | Size | Notes |
| --- | --- | --- | --- | --- |
| Menus, standard controls, dialogs | A | System-managed (native) | system | Do not override Toolbox conventions |
| Looks palette, readouts, status, diagnostics | A, B | Helvetica, or the system font where native | system | Coordinates and measurements |
| Countries | C | Helvetica Bold | 10 | Duck city dots. Built in #185 and #219 |
| National capitals | C | Helvetica Bold plus a square marker | 10 | Weight alone is subtle at 9 px, so pair it with a symbol. Not built |
| Large cities (population tiers 0 and 1) | C | Helvetica | 10 | Beside the dot. Built in #219 |
| Smaller cities (tiers 2 and 3) | C | Helvetica | 9 | Appear as the view zooms in. Built in #219 |
| Oceans | C | Palatino Italic | 12 | Letterspaced where the platform allows. Not built |
| Seas, gulfs, bays | C | Palatino Italic | 10 | Not built (#92) |
| Lakes | C | Palatino Italic | 9 | Not built |
| Mountains, deserts, ranges | C | Palatino | 10 | Not decided; wait for a data layer |
| Rivers | C | Not decided | | Horizontal-only rule conflicts with line labels |
| Info-card heading | A | Helvetica Bold | system | Was Palatino Bold; Palatino is now reserved for the physical world. Not yet in code |
| Info-card body | A | Helvetica | system | |
| Globe wordmark | | Not decided | | Revisit when there is a place to show it |

### Fallbacks

- **Classic:** Helvetica falls back to Geneva; Palatino to New York, then Times. These are
  proposals, not verified on hardware. Classic code now follows this for country and city names (Helvetica,
  then Geneva; #219). Palatino fallback and the Monaco scale bar are separate.
- **X11:** choose by XLFD pattern with a fallback list. Use the bold or oblique face only if the
  server has it; otherwise draw the plain face and rely on size and placement.
- **Style:** QuickDraw synthesizes bold and italic when a font has no true style, so the result
  is checked on the G4 before a style is relied on.

### Decisions and open checks

Owner, 2026-11-19: "take all your recommendations". Settled by that:

- Info-card headings are Helvetica Bold (Palatino is reserved for the physical world).
- Capitals are bold plus a square marker; bold alone is not the cue.
- Water labels start as black with the white halo; a dark blue is reconsidered only after water
  labels are seen on the G4.
- Mountains, deserts, ranges and rivers stay undecided until a data layer exists.
- Fallbacks are as proposed above (Helvetica to Geneva; Palatino to New York, then Times).
- Italic for countries was considered and rejected: italic is the water convention and is harder to
  read at 10 points. Capital letters or 11 points are the fallbacks if bold is too heavy.

Still to check, and not settled by this note:

- Which bitmap sizes and true bold or italic faces the owner's G4 has installed (E1 in this note).
- A tier-by-zoom rule for city sizes (9 versus 10 points) needs the G4 view to judge.
- Implemented in #219: bold countries, 10 and 9 point cities, Helvetica-then-Geneva on Classic. Not
  implemented: the capital marker (the city pack has no capital flag). The info-card heading is
  Helvetica Bold on X11 (#300) and on Classic (#370).
- The missing-Helvetica (Geneva) fallback on the G4 is waived and will not be checked (owner,
  2026-12-15).

![Map look with labels](images/labels-map-crisp.png)

*Hand-placed illustration on the existing 640x480 render. Positions are not derived from the data,
and the collisions (Egypt against Saudi Arabia, Alexandria against Cairo) are left in on purpose:
they are what placement has to solve. The fonts are open look-alikes (Nimbus Sans, P052) used only to
judge layout, not Helvetica or Palatino; on a real Mac the text is Apple's own rendering.*

## Font roles v1 (proposal, #61)

**Status:** the shared roles and native font resolution are accepted (owner, 2026-12-15; [ADR
0007](../adr/0007-font-roles.md)). Built from the owner's decisions of 2026-11-28 and the
[inventory](font-inventory-2026-11-28.md). Implementation status, 2026-12-15: the role table
(`include/globe/font_roles.hpp`, `src/core/font_roles.cpp`) is implemented. X11 resolves it for map
labels (#293) and for the toolbar, information card and palettes (#300). Classic resolves it for the
information-card heading (#370); its other call sites still choose fonts by hand. The remaining open
items are listed in #367.
Owner decisions this session: first pass has eight roles; the role table lives in the
portable core and each adapter resolves it; the info-card heading is the first migrated call site; data
names stay ASCII for now (UTF-8 may follow as an optional column); the owner wants tabular figures and
proper punctuation. Everything else below is for the owner to accept or change.

### Why

The inventory found 22 hand-written font calls, a `large ? 10 : 9` size ternary, copied save/restore
blocks, and on current Linux X11 the "Helvetica" labels draw in `fixed` because the server lists no
Helvetica core font. X11 chrome (toolbar, card, palette, preferences) never chooses a font at all.

### Family classes and fallback order

A role names a **class**; the class holds an ordered list. The first entry the system has is used. The last
entry is a last resort so chrome never vanishes; a label layer whose list resolves to nothing stays disabled
(existing rule).

| Class | Classic (QuickDraw) | X11 (core XLFD, as proposed) |
| --- | --- | --- |
| Sans (Helvetica) | Helvetica, Geneva, the system font | `helvetica`, `liberation sans`, `luxi sans`, `bitstream vera sans`, `fixed` |
| Serif (Palatino) | Palatino, New York, Times | `palatino`, `liberation serif`, `utopia`, `fixed` |
| Mono | Monaco, Courier | `liberation mono`, `luxi mono`, `courier 10 pitch`, `fixed` |

Every X11 name above was seen on a real X server: `helvetica` on the NetBSD 11.1 guest (bitmap sizes 8, 10, 12,
14, 18, 24); `liberation sans`, `liberation serif`, `liberation mono`, `utopia` and `courier 10 pitch` on the Fedora
laptop; `luxi *` and `bitstream vera sans` on the guest. `arimo`, `dejavu sans` and `p052` were removed: none was
visible as a core font anywhere I looked. `p052` is installed on the laptop but only through fontconfig, so it is
usable only if Xft is adopted; no core `palatino` exists on either machine. Evidence:
[inventory](font-inventory-2026-11-28.md).

The serif class is not used by any of the eight roles below (no terrain labels exist yet), so its list is a
placeholder. Palatino has no core-font equivalent on either machine checked. A fontconfig or Xft route would
resolve `Palatino` to P052, TeX Gyre Pagella or Palladio through fontconfig's metric aliases; that is one
more reason to evaluate Xft later. Liberation Serif is about 9.6% narrower than a Palatino clone (inventory), so
it is a last resort, not a layout-preserving substitute.

### The eight roles

Sizes are what the code uses today, so migration changes no pixels. Classic points / X11 pixels.

| Role | Class | Face | Classic | X11 | Numerals | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| Chrome (palette rows, prefs, buttons) | Sans, system font on Classic | Normal; bold marks the current row | 12 | 12 | Proportional | Classic keeps `TextFont(0)`: native chrome is not overridden |
| Card heading | Sans | Bold | 12 (About title 14) | 12 | Proportional | Owner 2026-11-19: Helvetica Bold. **First call site to migrate** |
| Card body | Sans | Normal | 12 | 12 | Tabular in measurements | Coordinates, distances and populations line up |
| Country name | Sans | Bold today; all capitals decided, after a comparison (see below) | 10 | 12 | Proportional | Halo; settled frame only |
| Large city (tiers 0 and 1) | Sans | Normal | 10 | 12 | Proportional | |
| Small city (tiers 2 and 3) | Sans | Normal | 9 | 10 | Proportional | X11 floor is 10 px: unhinted 9 px lost stems in the specimen |
| Tooltip (X11, PR #288) | Sans | Normal | 10 (not built) | 12 | Proportional | Same face as large city |
| Scale numerals | Mono | Normal | Monaco 9 | built-in 5x7 bitmap | Tabular, fixed cell | Portable bitmap is the fallback, as today |

### Rules

1. **Sizes by role.** No `TextSize(10)` at a call site. A scalable core font is never drawn below 10 px;
   the adapter raises the size and records that it did. Bitmap sizes are never scaled.
2. **True faces only.** Use bold only where the system has it. X11 falls back to the plain face when the
   server has no bold. QuickDraw synthesizes bold and italic, so a synthesized style is relied on only
   after a G4 check.
3. **Tabular figures.** A role marked tabular must show digits of one width. The adapter measures `0`
   to `9` in the resolved face. If they differ it draws numerals in fixed cells of the widest digit (the
   bitmap scale font already does), or it picks the mono class. Helvetica and Liberation Sans digits
   already match; Palatino's are not assumed to.
4. **Typographic punctuation in our own UI strings, never in data names.** Curly quotes, en and em dashes,
   the multiplication sign and the degree sign are used where the resolved character set has them. Mac Roman
   has all of them; ISO 8859-1 has the degree and multiplication signs but not curly quotes or the dashes.
   X11 could use an `iso10646-1` face for the rest. **Decided (owner, 2026-12-15):** the fallback
   happens at the encoding boundary. Where a front end converts a UI string into its native character set,
   it maps each typographic character that set has and substitutes plain ASCII for each one it lacks
   (straight quotes, a hyphen for the dashes). Call sites and the role table never substitute
   ([ADR 0007](../adr/0007-font-roles.md), decision 4).
5. **Names are ASCII for now.** `Places::parse` rejects bytes outside 32 to 126, which matches the
   Latinized-names decision. A UTF-8 optional column is a separate, later format change (ADR 0007).
6. **One native handle per role, resolved once at startup**, kept for the process lifetime. Missing
   families are reported, not silently replaced (see the inventory: today's Helvetica to `fixed` fallback is
   invisible).

### Country names in capitals (decided)

**Status:** decided: country names will be drawn in all capitals (owner, 2026-12-07 on #38, confirmed
2026-12-15). Country labels stay bold until the owner has seen a matched bold-versus-capitals comparison
(owner, 2026-12-15); the comparison checks how capitals render and wrap, and does not reopen the choice. The
owner first asked on 2026-11-29 whether country names should be ALL CAPS instead of bold. The analysis below
predates the decision and is kept for the wrapping evidence. The note already named capitals
as a fallback "if bold is too heavy" (see the decisions list above). Claude's analysis, not a decision:

**For capitals.** Capitals are the traditional cartographic form for countries and other areal features, and
the MapPoint 2004 screenshot the owner shared uses spaced capitals for states and countries. They would free
bold for capitals-as-cities (the design already pairs a bold name with a square marker for national
capitals) so that each cue carries one meaning: capitals for areas, weight for importance. They also remove the
dependence on a true bold face: Classic synthesizes bold when a family has none, and the owner's G4 has not
been checked (rule 2 above).

**Against, measured.** 177 country names from `data/countries.gpol`, Liberation Sans advances at 10 px, no
kerning, wrapped at the placer's 80 px (`kCountryLabelWidth`) with at most three lines (`kMaxLabelLines`).
The wrap is a re-implementation at spaces, not the project's `wrap`; advances are unhinted design widths.

| Style | Mean width | Names wider than 80 px | Names needing 3+ lines | Names needing 4+ lines |
| --- | --- | --- | --- | --- |
| Bold, mixed case (today) | 47.0 px | 15 | 2 | 0 |
| Regular, capitals | 56.5 px | 20 | 4 | 1 |
| Bold, capitals | 57.7 px | 21 | 4 | 1 |
| Regular, capitals, +1 px tracking | 65.3 px | 39 | 5 | 1 |

Capitals are about 20% wider on average than today's bold. More names wrap, and one ("French Southern and
Antarctic Lands") would need four lines where the placer allows three, so it would be truncated or dropped.
One pixel of tracking on every country label roughly doubles the number that wrap, so tracking, if used at all,
belongs to the largest area labels only (adaptive to the feature's size on screen; Classic has `CharExtra`,
not yet run on the G4). Capitals also lose word shape on long names, which is worth judging by eye.

**What would settle it.** A blind comparison of bold, capitals and tracked capitals on the same names at 10 px,
on the same harness as the 2026-11-29 face comparison, and a look at real label sets on the globe (more
wrapping changes which names survive). Not run. If capitals are adopted, the role table changes the country
row's face to regular capitals, the wrap limit or the line cap may need revisiting, and this section becomes a
decision.

### Not in this pass

Capitals, oceans, seas, lakes, mountains, rivers and the wordmark have no data layer yet. Tracking
(letterspacing) is left out of the first pass, not ruled out: Classic has `CharExtra(Fixed)` (declared in the Retro68
multiversal `Multiverse.h`, trap 0xAA23; not yet run on the G4), and X11 would draw character by character.
Corrected 2026-11-28: an earlier draft said QuickDraw has no native tracking.
Xft or fontconfig is not proposed here; whether to adopt it is an owner decision once the inventory covers
the NetBSD and Debian targets.

## Surface A: Classic Mac chrome

- **Do not hard-code font numbers.** Apple's Font Manager documentation says to refer to a font by
  name, not family ID, because IDs differ between systems ([Storing a Font Name in a
  Document](https://developer.apple.com/library/archive/documentation/mac/Text/Text-202.html)). The
  historical constants list Helvetica as 21 but have no Palatino entry ([Summary of the Font
  Manager](https://developer.apple.com/library/archive/documentation/mac/Text/Text-277.html)).
- **Detect a missing font.** `GetFNum` returns 0 for a font that is not installed, and 0 is also the
  system font, so compare the name afterwards ([GetFNum](https://developer.apple.com/library/archive/documentation/mac/Text/Text-225.html)).
  Proposed fallbacks: Helvetica to Geneva, Palatino to New York or Times.
- **What is installed.** Alan Wood's list shows Palatino, Geneva, Charcoal, New York, Times and
  Chicago with Mac OS 9, and Helvetica with Mac OS 9.2 ([source](https://www.alanwood.net/fonts_mac.html)).
  That page is about Unicode coverage, so the Helvetica entry may describe an extended version and an
  older Helvetica may be present on earlier systems. **Not verified on hardware.** Do not assume
  identical files or variants across installs.
- **Sizes.** Classic bitmap fonts exist at fixed sizes and scale poorly without an outline. Pick
  label sizes that are installed (experiment E1).
- Menus and standard controls stay system-managed.

![Info card](images/mockup-info-card-2x.png)

*Info card mock-up at 2x (Palatino-style Bold heading, Helvetica-style body), with look-alike fonts.*

![Looks palette](images/mockup-palette-3x.png)

*Looks palette mock-up at 3x. Real controls would use the system font.*

## Surface B: the Unix stack

The X11 front end already draws with X core fonts (see [toolbar.md](../toolbar.md)).

- Proposed: choose by XLFD pattern with a fallback list, never a single font.
- The X.Org Adobe bitmap font set carries Adobe and DEC notices that permit use, copying,
  modification and distribution provided the notices are kept
  ([Debian copyright file](https://metadata.ftp-master.debian.org/changelogs/main/x/xfonts-75dpi/stable_copyright)).
  I did not confirm the families in that package from a source; to my knowledge it has a Helvetica
  but no Palatino. These would be fonts the machine already has, not fonts Globe ships.
- A serif for areas without Palatino: New Century Schoolbook, Charter or Utopia. Unverified here.
- **To check on NetBSD:** `xlsfonts` on the G4, and whether fontconfig or Type 1 URW fonts are installed (E5).

## Surface C: map labels with system fonts

Because no glyph data is bundled, labels are drawn by the platform's own text calls over the shown
frame, and the core does the layout. What follows from that:

- **Pixels differ by machine.** Labels depend on the installed fonts and, on a Mac, on the font
  smoothing setting (to verify). The app cannot force crisp or anti-aliased text. The framebuffer,
  its checksums and the pins are untouched, because labels are not part of them.
- **Placement stays testable.** Placement is a pure function of the candidates, the view and a text
  measuring interface that the platform supplies. Tests run it with fixed fake widths and check the
  resulting boxes, not pixels. #36's request for a shared text function with a pixel golden becomes
  a shared placement function with a layout golden.
- **Draw path.** Two choices to try: draw into the offscreen copy before it is presented, which avoids
  flicker, or draw on the window after the copy and redraw on update events (E6).
- **Cost.** There is no glyph storage and no blend code. The cost is the platform's text drawing, and
  a halo means extra draws per label (E2, E3).
- **Wrong or missing fonts** fall back to the closest installed font and the labels still work, with
  placement based on whatever the platform measures.

If the owner ever wants identical pixels everywhere, the alternatives are hand-drawn bitmap glyphs
owned by the project (no licence issue), or look-alike fonts such as URW Nimbus Sans and P052 (AGPL-3
with an exception for PostScript and PDF documents, per the [Debian copyright file](https://doc.duckcorp.org/cgi-bin/dwww/usr/share/doc/fonts-urw-base35/copyright))
or TeX Gyre Heros and Pagella (GUST Font License, based on the LaTeX Project Public License 1.3c, per
the [Launchpad copyright file](https://answers.launchpad.net/ubuntu/lunar/+source/tex-gyre/+copyright)).
Their compatibility with a GPL-3.0-or-later program is not verified. Not proposed.

## Licensing

- **Using installed fonts** involves no redistribution by Globe.
- **Embedding is the problem to avoid.** Palatino was designed by Hermann Zapf in 1950, and the
  Palatino Linotype outline data is owned by Heidelberger Druckmaschinen AG, represented by Linotype
  Library GmbH ([Microsoft font page](https://learn.microsoft.com/en-us/typography/font-list/palatino-linotype)).
  A Monotype end-user licence (one hosted copy, [EULA](https://thaifaces.com/resources/license/EULA-Monotype-Font-Software.pdf))
  defines font software to include bitmap representations, forbids converting it or making
  derivative works, and allows embedding only in documents. If Apple's Helvetica and Palatino are under
  similar terms, rasterizing them into glyph data in the repository or a binary would need a written
  licence. I could not read Apple's own licence; this is not legal advice.
- **The mockups** were made with URW look-alike fonts as local stand-ins. The fonts are not in the
  repository and the images show rendered text only.

## Cartographic conventions

From the general references on map typography ([overview](https://en.wikipedia.org/wiki/Typography_(cartography))):

- Typeface mainly separates feature classes; italics are common for water; capitals are sometimes
  used for larger features or national capitals.
- Letterspacing should be sparing and even, and is discouraged for line labels.
- Halos help where labels cross detail; horizontal text reads best; legibility comes first.

I read a summary, not Imhof or a historic atlas directly. The atlas references to compare against
still need to be chosen by the owner.

## What the mockups showed

![Crisp against anti-aliased](images/labels-compare-4x.png)

![Relief look with labels](images/labels-relief-crisp.png)

The mock-ups used 1-bit and anti-aliased text from outline look-alikes. With system fonts the app
does not choose between them, but the other findings still apply:

- **Halos are needed on Relief.** Plain text over the shaded terrain was hard to read without a 1 px outline.
- **Serif size.** A serif at 11 px was legible but marginal; sans at 9 px was fine. This was on a
  desktop screen with look-alike fonts, so the G4's display and real Palatino sizes must be checked.
- **Collisions are certain** at 640x480 with a dozen labels; #38 must resolve them deterministically.
- **Capital weight is not enough.** 10 px bold against 9 px regular is barely different. Use a marker.
- **Rough 1-bit text** from an outline at 9 to 11 px is why installed bitmap sizes (E1) matter.

## Technical comparison (host-side experiment)

Option fonts are not Globe's decision: **system fonts stay primary** (owner, 2026-11-07). This section
measures the alternatives so the fallback is known. Code is in `tools/typography-experiments/`
(host-only, not in CMake; it downloads libschrift and FreeType and commits neither).

**Method and limits.** x86-64 Linux host, gcc `-Os`, stripped, one run each, 200 repeats over seven
labels (81 glyphs, with diacritics). Stand-in fonts are URW P052 and Nimbus Sans, not Helvetica or
Palatino. **These are not PowerPC figures and say nothing about G4 speed.** Treat them as relative
cost and as memory and size shape only.

| Option | Binary added (stripped) | Library heap peak (11 px) | Allocs per pass | us per label (host) | Font data shipped |
| --- | --- | --- | --- | --- | --- |
| Base (empty program) | 14,336 B | - | - | - | - |
| QuickDraw system fonts | none | none in Globe | none | not measured (needs G4) | none |
| A. libschrift runtime | +8.4 KB | about 45 KB (265,606 to 280,230 B including the 220 KB font file the test loads) | 304 | 22 to 37 | the font file |
| B. FreeType runtime, TrueType + smooth + mono, hinted | +209 KB | about 40 KB (40,069 B hinted; about 10 KB unhinted) | 161 hinted, 80 unhinted | 16 to 69 | the font file |
| B'. as B plus autofit | +287 KB | about 29 KB (hint-less light mode) | 334 | 38 to 62 | the font file |
| C. build-time glyph pack, 1 bpp, 319 glyphs at 11 px | tiny reader | about 5.9 KB (2,716 B bitmaps + 3,190 B index) | 0 | not measured | the pack |

Pack size per face and size: 1 bpp 2.2 to 3.8 KB, 8 bpp 9.5 to 20.6 KB, plus a 3.2 KB metrics index
(repertoire: ASCII, Latin-1, Latin Extended-A). Two faces at three sizes would be roughly 35 KB at
1 bpp or 150 KB at 8 bpp.

![Renderer comparison](images/labels-renderers-3x.png)

*P052 at 11 px: libschrift, FreeType hinted, light, 1-bit hinted and unhinted. Mono hinting gives
uneven letter spacing; unhinted and light are the most even.*

What this shows:
- libschrift is far smaller than FreeType in code and similar in speed on the host, but it has no
  hinting, and it has no 1-bit mode.
- Neither runtime option avoids shipping font data. That is the licensing problem, not the code size.
- FreeType hinting costs about 2x on the host and helps little at 9 to 13 px in these samples.
- A pack is the cheapest at run time but is derived font data, so it needs the licence for the source
  font. With an open source font only, it would not be Helvetica or Palatino.

## Licensing of the options (from licence texts, not legal advice)

- libschrift: ISC. FreeType: FreeType Licence (BSD-like with a credit clause, compatible with GPLv3
  but not GPLv2) or GPLv2-or-later. Both are compatible with a GPL-3.0-or-later program.
- Fonts: see Licensing above. Apple's own licence was not read; URW and GUST compatibility with
  GPL-3.0-or-later is not verified.
- Any runtime or pack that shipped Apple Helvetica or Palatino data is ruled out; nothing here does.

## Recommendation

1. **System fonts first** on both platforms. No bundled font data, no renderer dependency.
2. **Do not add libschrift or FreeType now.** If the owner later wants identical pixels, libschrift is
   the smaller step, and only with an open font (URW or TeX Gyre) after the licence check.
3. **Smallest useful #36 experiment:** a placement function with a text-measure interface, tested
   with fake widths and a layout golden, plus one QuickDraw label drawn over the shown frame on the G4
   for E1/E3/E6. Needs the owner's authorization for the hardware part.
4. Open questions: Mac Roman coverage of the names; real Helvetica/Palatino sizes on bare OS 9;
   draw path; whether the Unix stack should match.

## Practical constraints

- Turn budget: labels must fit the per-turn budget (under 20 ms on bare OS 9).
- Moving or refining: whether labels show only when settled or also over the zoom preview belongs to #38.
- Text encoding: QuickDraw strings are Mac Roman, while data names are likely UTF-8. Some letters
  (Turkish, Polish and others) may lack a Mac Roman glyph. **Check the character set** before
  settling which names can be shown.
- **Names are Latinized (owner decision, 2026-11-09).** Globe is an American atlas, so display names
  are Latin-script and fit Mac Roman where possible; no Unicode or script fonts are bundled. Names
  that do not fit get a reviewed Latinized or transliterated form from the atlas name profiles
  (#52, #91), while the full-fidelity name stays in the catalog. Mac Roman covers most Western
  European diacritics but not, as far as I know, Polish, Czech, Romanian, Hungarian, Turkish or
  non-Latin scripts. Estimated cost of bundling glyphs instead, extrapolated from a host measurement of
  319 glyphs at 11 px (not G4 figures): about 35 KB for Latin at 1 bpp, about 170 KB with extended
  Latin, Cyrillic and Greek, and about 560 KB for one CJK face. Not proposed. The encoding question
  is tracked on #84.
- Geographic priorities come from #52/#53 (identity, selection, label priority). Typography consumes
  them and hard-codes no rankings.

## Experiments, with acceptance criteria

| # | Experiment | Done when |
| --- | --- | --- |
| E1 | Which Helvetica and Palatino sizes exist as bitmaps or outlines on the G4, and how they read at 9 to 12 px | Size list and screenshots recorded for bare OS 9 and Classic on Tiger |
| E2 | Halo method (offset draws or other) on Relief and Map | Choice recorded; no label unreadable on the standard views (X11 comparison: [label halos](../research/label-halos.md)) |
| E3 | Cost of a screenful of labels | Milliseconds on bare OS 9 within the turn budget |
| E4 | Font inventory on the G4 (names, sizes) | List recorded for both OS states; fallbacks confirmed |
| E5 | `xlsfonts` and fontconfig on the G4 for the Unix stack | List recorded; Unix stack chosen |
| E6 | Draw path: offscreen copy before presenting versus on the window after | Flicker and cost recorded; choice made |

E1 and E3 to E6 need the G4 and the owner's authorization.

## Backlog

Linked, not duplicated: #36 (text foundation; its scope changes under the system-font decision),
#38 (labels), #37 and #39 (readout, scale bar), #45 (palette), #44 and #46 (cursor, menus), #52 and
#53 (data and label priorities). No typography epic; this fits under #35. One focused issue covers
font roles, lookup and fallback for platform chrome and labels, which none of the above owns.

## Portable placement contract (#36)

`place_labels` takes a shown-frame camera, a caller-selected batch of geographic anchors,
and an installed-font measurement callback. Candidates carry borrowed display text and
an area or point role. The provider resolves that role and the string for its platform,
then returns conservative painted bounds relative to the baseline, including any
overhang or decoration the adapter will draw. An unavailable or unrepresentable run
returns no metrics. Font choice, glyph coverage and encoding resolution belong to #61.
The adapter must draw the same resolved run that it measured.

Each label is centered on its projected anchor, snapped to integer pixels. The layout
rejects rear-facing and off-viewport anchors and drops whole labels if the box crosses
the viewport or orthographic limb. Higher priorities win overlaps, with caller input
order breaking ties. Edge contact is allowed. The output identifies each candidate,
its baseline and its half-open painted box. A smaller output cap gives a prefix of a
larger layout with the same candidates and metrics.

The caller supplies up to 256 candidates and storage for up to 32 results. An oversized
candidate batch is rejected so the caller controls preselection. The placer uses a
512-byte order array and allocates no heap memory. It makes at most 256 measurement
calls; providers remain responsible for bounding per-run measurement costs. These caps
are starting limits to validate on the G4.

For #119, use the settled-frame camera and redraw labels on exposes using placements for
the displayed frame. X11 can prototype text after the full XPutImage, using the map
viewport and the same font for extents and drawing. QuickDraw can try equivalent text
after CopyBits, translating the baseline into the window port and preserving its clip
and font state. Compare that with drawing into the native presentation copy before
blitting. Keep both experiments outside the portable framebuffer and refinement stages.
This slice links no label call into a frontend. Native drawing, font fallback and compact
build size/partition measurements still need evidence.
