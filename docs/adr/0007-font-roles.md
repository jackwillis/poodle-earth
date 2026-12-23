# ADR 0007 — Font roles and lookup

**Status:** Draft proposal, 2026-11-28 (#61). Not accepted; the owner decides. The number is provisional:
0006 is claimed by three open branches. The role table it proposes is implemented in the portable core and used
by X11 (#293, #300); Classic does not use it yet (#367). Acceptance of this ADR is still the owner's decision.

## Context

Font choice is spread over 22 calls in the platform shells. Classic code sets `TextFont`, `TextSize` and
`TextFace` at each site and saves and restores them by hand. X11 loads three XLFD names for map labels and
leaves every other window on the server default. On a current Linux X server the Helvetica pattern matches
nothing, so the labels silently use `fixed`
([inventory](../design/font-inventory-2026-11-28.md)). Owner policy stands: use the fonts the system has,
bundle none (2026-11-07), Helvetica for functional text and Palatino for the physical world (2026-11-19),
names Latinized and ASCII for now (2026-11-09, 2026-11-28).

## Decision (proposed)

1. A **role table in the portable core** (`include/globe/font_roles.hpp`, no platform headers, no
   allocation, no exceptions). Eight roles to start: chrome, card heading, card body, country name, large
   city, small city, tooltip, scale numerals. Each role names a family class (sans, serif, mono), a face, a
   size per platform, and a numeral style (proportional or tabular).
2. **Family classes hold ordered fallback lists** per platform. The core exposes
   `resolve(role, probe)`, where the adapter supplies a probe that says whether a family exists; the result is the
   first family the probe accepts, or the class's last resort.
3. **Adapters resolve every role once at startup** into a native handle (QuickDraw font number and
   `FontInfo`; X11 `XFontStruct` and GC), measure, draw and own encoding. Call sites ask for a role, never a
   size. Classic gets one `apply_role` helper that restores the previous text state.
4. **Rules the table encodes:** no scalable core font below 10 px on X11; true faces only unless a G4 check
   accepts a synthesized style; tabular numerals by measurement with a fixed-cell fallback; typographic
   punctuation in our own UI strings, never in data names. See
   [typography.md](../design/typography.md#font-roles-v1-proposal-61).
5. **Identical glyph pixels across platforms are not required.** Roles and fallback order are the contract.

## Consequences

- One place to change a size or add a fallback; migration proceeds one frontend and one role at a time,
  card heading first.
- X11 gets visible, testable fallback behavior (a Xvfb test can run with and without Helvetica).
- The measurement callback of #36 is unchanged; adapters still return conservative painted bounds.
- Classic detection of a missing family keeps working because none of the named families is the system
  font; the table marks roles that name the system font so the adapter does not read font number 0 as
  missing.
- Memory cost is a constexpr table of a few hundred bytes plus eight native handles.

## Alternatives considered

- **A cascading stylesheet engine** (inheritance, selectors, units). With eight roles it adds code and
  memory for no gain on the target machines. Rejected for now.
- **Per-frontend tables.** Simpler to start, but the duplication is the problem this ADR fixes. Rejected;
  the owner prefers portable code.
- **Xft or fontconfig on X11.** Better coverage, antialiasing and `iso10646-1`, and it would let UI strings
  use curly quotes. It adds a library to the Linux archive and the pkgsrc package, so it needs owner
  approval (AGENTS.md section 2) and inventory of NetBSD first. Deferred, not ruled out.
- **Bundled fonts or glyph packs.** Contradicts the owner's policy. Rejected.

## Encoding

Place and country names stay printable ASCII in the packs, as the parser enforces. If non-ASCII names are
wanted, the proposal is an **optional UTF-8 column**: ASCII is already valid UTF-8, so the display name stays
as is and a new pack version adds a native-name column that adapters convert to Mac Roman or ISO 8859-1 at
draw time, falling back to the ASCII name for anything the platform cannot show. UTF-16 is not recommended: it
doubles name size, is not ASCII-compatible and brings byte-order handling, and it does not help Mac Roman.
That change needs its own ADR and an owner decision; it is not part of this one.

## Validation plan

Host tests with a fake probe (first present, only the last resort present, none present, system-font role),
a numeral-measurement test, a Xvfb test with and without a Helvetica core font, and a Retro68 compile.
Visible sizes, true bold and italic, and the Geneva fallback need the owner's G4.
