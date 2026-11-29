# Font inventory and evidence, 2026-11-28 (#61)

**Status:** evidence for the [font roles proposal](typography.md#font-roles-v1-proposal-61) and
[ADR 0007](../adr/0007-font-roles.md). Read-only: no code, data or font changed. Written by Claude
Code (Sonnet 5.5) at the owner's request. Host measurements are Fedora 44, X.Org/XWayland and a private
Xvfb; **nothing here was run on a Macintosh or on NetBSD.** Web facts cite their source and were not
checked against hardware.

## Findings

1. **On a current Linux desktop the X11 map labels are not Helvetica.** The labels ask for
   `-*-helvetica-medium-r-normal--12-*-*-*-*-*-iso8859-1` and fall back to `fixed`. This laptop's
   X server and Xvfb list **0** Helvetica core fonts, so both draw the bitmap `fixed` face (specimen
   below). Debian does not install the bitmap Helvetica set (`xfonts-75dpi`) by default
   ([package page](https://packages.debian.org/trixie/xfonts-75dpi)). NetBSD ships a bitmap Helvetica in
   its X sets ([tech-x11 thread](https://mail-index.netbsd.org/tech-x11/2019/08/08/msg002015.html)), so
   the NetBSD target probably works, but I have not looked on the NetBSD test VM.
2. **The X11 chrome never chooses a font.** The toolbar, info window, looks palette and preferences pane
   create a GC with no font (`info_window.cpp:27`, `style_window.cpp:30`, `prefs_pane.cpp:31`,
   `main.cpp:186`), so they draw in the server default. Only the map labels attempt a role.
3. **The server does offer usable scalable core fonts here:** Liberation Sans, Liberation Serif,
   Liberation Mono, Liberation Sans Narrow, Utopia, Bitstream Charter, Courier 10 Pitch, plus `fixed`.
   `XLoadQueryFont` with a pixel size of 12 loads Liberation Sans. They are unhinted outlines drawn
   without antialiasing by the core protocol.
4. **They fail at 9 px.** In the specimen, Liberation Sans at 9 px drops stems ("L berat on", "Karach",
   "Benga uru"); 10 px is acceptable and 12 px is good. X11 already draws small cities at 10 px
   (`x11/main.cpp:205`); Classic draws them at 9 pt. The specimen is the reason not to copy Classic's 9 to X11
   when sizes are unified: X11 needs a minimum size of 10, or a hinted bitmap face at 9.
5. **Digits.** All the scalable faces tried have equal-width digits at 10 and 12 px (Liberation Sans
   `1111111111`, `0000000000` and `8888888888` measure the same width). Helvetica and Arial digits are
   tabular by design; Palatino's are not guaranteed, and I did not test any Macintosh face. The runtime
   can test the property directly by measuring `0`-`9`.
6. **Classic font lookup is safe for our families.** `GetFNum` yields 0 for "not installed", which is
   also the system font's number. Helvetica, Geneva, Palatino, New York and Monaco are not the system
   font, so 0 means missing for them today (`os9/main.cpp:602`, `scale_label.cpp:24`). It would be wrong
   for a role whose family is the system font itself. The role table must say which entries are "the
   system font" so the adapter does not treat 0 as missing there.
7. **OS 9 ships the families we name.** Mac OS 9 included Charcoal, Geneva, Helvetica, Monaco and Palatino
   among others, and the classic city fonts include New York and Times
   ([Alan Wood](https://www.alanwood.net/fonts_mac.html), [Low End Mac](https://lowendmac.com/2000/macintosh-system-fonts/)).
   Which bitmap sizes and true bold or italic faces are installed on the owner's G4 is **still unknown**;
   that stays a hardware check.

## Call sites

Counts are from `grep` at origin/main `1e3542b`: 22 font calls in `src/platform`, none in `src/core`.

| Where | What it does | Role it serves |
| --- | --- | --- |
| `os9/main.cpp:602-604` | `GetFNum` Helvetica, else Geneva | country name, city labels |
| `os9/main.cpp:630-634, 680-699` | 10 pt bold countries; `large ? 10 : 9` plain cities; saves and restores font, size, face | country name, large city, small city |
| `os9/scale_label.cpp:24-36` | `GetFNum` Monaco; skip if missing; draws into a private port | scale numerals |
| `os9/sidebar.cpp:61-63, 94-128` | `TextFont(0)` 12 pt; bold for the current looks row and the card title | chrome, card heading, card body |
| `os9/prefs_window.cpp:79-84` | `TextFont(0)` 12 pt, bold heading | chrome |
| `os9/about_window.cpp:69-75` | `TextFont(0)` 14 pt bold title, 12 pt body | card heading, card body |
| `x11/main.cpp:189-208` | three XLFD loads (Helvetica 12 plain, 12 bold, 10 plain) with `fixed` fallback; three GCs | country name, large city, small city |
| `x11/main.cpp` (tooltip, PR #288) | reuses the 12 px label font | tooltip |
| `x11/main.cpp:885-896`, `info_window.cpp`, `style_window.cpp`, `prefs_pane.cpp` | draw with the GC's default font; `info_window.cpp:53` queries it for wrapping | chrome, card heading, card body |
| `src/core/scale_overlay`, `compass_overlay` | built-in 5x7 bitmap digits, fixed 6 px cell | scale numerals (portable fallback) |

Observations: Classic chrome uses `TextFont(0)` (the system font), which matches the policy of not
overriding native chrome; the same font number carries both card heading and body, differing only in
face. The size ternary and the save/restore block are the main duplication. X11 has no equivalent of
`apply_role`.

## NetBSD 11.1/amd64 guest (measured 2026-11-28)

Run in the persistent test guest on a new overlay (`L3-fonts-20261128`), Xvfb inside the guest. Raw notes
are in the fixture's `evidence/20261128-font-inventory/README.txt`.

- **Bitmap Helvetica is present** (Adobe, 75 dpi), medium and bold, at pixel sizes 8, 10, 12, 14, 18 and 24.
  The three X11 label loads (12 plain, 12 bold, 10 plain) all match. A request for 9 px loads, but 9 is not
  in the size list, so it is not a true 9 px strike.
- **No Palatino.** `palatino` matches nothing; `p052`, Pagella and Palladio are neither core fonts nor in
  fontconfig on the guest. New Century Schoolbook, Charter and Utopia bitmaps exist.
- **Liberation fonts are installed as TTF files** and fontconfig sees them, but there are no core XLFD
  matches for `liberation sans` or `liberation serif`, unlike on the Fedora laptop. Core scalable families
  that do match: Bitstream Vera Sans/Serif/Mono, Luxi Sans/Serif/Mono, Charter, Courier 10 Pitch, Utopia.
- **Digits:** equal widths within each face tested (Helvetica 10 and 12, Luxi Sans 12, New Century
  Schoolbook 12). Bitstream Vera Sans 12 is wider (80 per ten digits against 70).
- **Implication:** the current X11 label code works as written on NetBSD and falls back to `fixed` on a
  current Linux desktop. A stack with `helvetica` first and `liberation sans` second covers both machines
  I checked. `p052` appears only in fontconfig on the laptop, so it cannot be in a core-font list.

## Specimen (Xvfb, 24-bit, scaled 2x for reading)

Digits row and three city names set in each face the X server offers, with widths of ten `1`, `0` and `8`
(pixels): `fixed` 60/60/60; Liberation Sans 12: 70/70/70, 10: 60/60/60, 9: 50/50/50; Liberation Serif,
Utopia and Liberation Mono 10 to 12: equal. The picture is not committed (the repository stores no
binaries); it is reproducible with a 30-line Xlib program and `import -window root`.

## Metric compatibility, measured (2026-11-28)

Question from the owner: how close are the fallback faces to the faces we name? Method: unhinted advance
widths from each font file's `hmtx` table, summed over all 304 city names in `data/cities.gplc`, as a fraction
of the em. This ignores kerning and the integer rounding that hinting or a pixel grid adds at 9 to 12 px, so it
bounds the design-level difference only.

| Candidate | Compared with | Mean per-name width difference | Largest | Whole-set total |
| --- | --- | --- | --- | --- |
| Liberation Sans | Nimbus Sans (a Helvetica clone) | 0.02% | 0.04% | +0.02% |
| Noto Sans | Nimbus Sans | 5.10% | 15.17% | +5.00% |
| Liberation Serif | P052 (a Palatino clone) | 9.53% | 13.97% | -9.63% |

Reading: Liberation Sans, which is metric-compatible with Arial, lays out the city names in the same width as
the Helvetica clone, so it is a safe second entry after Helvetica. Noto Sans is about 5% wider on average and up to
15% wider on one name, so swapping it in would change which labels fit. Liberation Serif, which follows Times,
is about 9.6% narrower than a Palatino clone, so a Times-like fallback does not preserve Palatino's layout.
Bitstream Charter was not measured (no font file found for it). Source Sans and Source Serif are not installed on
this machine and were not measured. Digit widths at 10 and 12 px on a real X server agree between bitmap
Helvetica (guest) and Liberation Sans (laptop): 60 and 70 per ten digits.

## Free substitutes for the named families (research, not hardware)

- **Helvetica:** [Nimbus Sans, TeX Gyre Heros and Liberation Sans / Arimo](https://typosetting.linuxfromscratch.org/files/PDF-substitutes/helvetica-arial-substitutes.pdf)
  are the metric-compatible free options. Liberation Sans is present on this machine as a core font;
  fontconfig here maps `Helvetica` to Nimbus Sans.
- **Palatino:** [TeX Gyre Pagella](https://ctan.org/pkg/tex-gyre-pagella) and URW's P052 (present here
  through fontconfig, not as a core font). Neither is a core X font on this machine, so Palatino has no
  X11 core equivalent here; Liberation Serif or Utopia would be the nearest present.
- **Licences:** TeX Gyre is under the GUST Font Licence per CTAN. I did not check Liberation's or URW's
  licence text. The project does not bundle fonts, so this only matters for what a package or archive might
  depend on.
- **Screen advice.** Bringhurst's few pages on screen text favour faces with low contrast, a large
  torso, open counters and sturdy terminals ([summary](https://typographica.org/?p=10147), second-hand;
  I have not read the passage). That favours Geneva, which was drawn for the screen, at the smallest sizes
  and Helvetica/Liberation Sans from 10 px up.

## Not done, and why

- **G4 font list and bitmap sizes:** needs owner hardware time.
- **NetBSD macppc (the G4's NetBSD) and a Debian image:** not checked. The amd64 guest answers for
  NetBSD's X sets in general, but I did not look at the macppc sets.
- **Xft/fontconfig:** not evaluated beyond noting it would be a new dependency (AGENTS.md section 2).
