# Accessibility audit, 2026-12-28

Status: a dated record. Every finding describes `main` at `5a0312bf60e4b5460e4b6676b90cdf0303a985c3`, and
stays as written when a later change corrects it. The Status column says what was open on that date; the
issues and pull requests say what has happened since. It makes no claim that Poodle Earth conforms to any
standard, and it is not a list of assigned work. Guidance drawn from it is in the [accessibility
reference](design/accessibility.md).

**Seen** means observed on X11 on Linux x86-64, on a private display, with real key and pointer events.
**Source** means read in the code and not run. The rows marked * gave the same result on the published
v0.1.6 Linux build (`fa5821a`).

**Integrated since, 2026-12-30** (the table below is unchanged). [#480](https://github.com/jackwillis/poodle-earth/pull/480) is on `main`: the two
key findings are corrected on X11. [#433](https://github.com/jackwillis/poodle-earth/pull/433)'s correction to closing the controls list arrived
with [#484](https://github.com/jackwillis/poodle-earth/pull/484), on X11 only; Classic follows in
[#486](https://github.com/jackwillis/poodle-earth/issues/486). Checked on Linux hosts only, not on the G4.

## Findings on X11 (seen)

| Finding | Where | Status |
| --- | --- | --- |
| * Escape quit while measuring, with a place selected, and on a second press after Find. Ctrl-Q and Alt-Q quit, Alt-B switched borders | `on_key`, `src/platform/x11/main.cpp` | draft [#480](https://github.com/jackwillis/poodle-earth/pull/480); quitting with Ctrl-Q stays, on purpose |
| * `?` opened Find on a US layout, and did nothing on German, French and Russian ones | the same | draft #480 |
| * Entering Measure changed no pixel in the main window. The open hand and the pointing hand are the same X cursor | `main.cpp` | workspace, [#404](https://github.com/jackwillis/poodle-earth/issues/404) |
| * No key scrolls the card or the controls list. At 640x480 the list stopped before Find, Measure and quit | `info_window.cpp` | #404 |
| * Closing the controls list said nothing was selected while a place was | `toggle_help` | known; corrected in draft [#433](https://github.com/jackwillis/poodle-earth/pull/433) |
| * No focus mark on the globe. Tab reaches nothing in the main window | | #404 |
| No key clears a selection, chooses a feature on the globe, places a measuring point or changes units | | #404 |
| One arrow press is 10 degrees at every zoom. Right moved the view 5% of its width at the start, 98% at the closest zoom | `kArrowStepDegrees`, `src/core/app.cpp` | waits for the movement and zoom design |
| At 640x480 under openbox, the toolbar opened entirely below the screen. Only it holds the switches for country and city names. Find covered the card | | #404 |
| Relief: 83% of black letter pixels over deep sea were under 4.5:1, and 67% under 3:1. Over land almost none were. Map: 2% under 4.5:1 | label drawing | halos in draft [#470](https://github.com/jackwillis/poodle-earth/pull/470) |
| Selection orange on Map has a luminance contrast of about 1.0 to 1.3 with greens and sea. The dotted fill and the black edge of the city pointer survive in gray; the country outline nearly goes | highlight drawing | map style work, [#25](https://github.com/jackwillis/poodle-earth/issues/25) |
| At the opening zoom 257 of 323 cities had another within 12 pixels; at the closest zoom, 40 | | #404 |
| A slip of 3 pixels during a click still selects; 4 pixels turns the globe | `kDragSlopPx` | none |
| Map and card text is 10 or 12 pixels, with no setting | `src/core/font_roles.cpp` | [#61](https://github.com/jackwillis/poodle-earth/issues/61) |
| Nothing appeared on the accessibility bus. A GTK 4 button on the same bus appeared with its name and role | | toolkit choice, [#183](https://github.com/jackwillis/poodle-earth/issues/183) |

**What worked well (seen).** Find works by keyboard, takes the keyboard and gives it back under a window
manager, scrolls, filters and explains an empty result. Left undoes Right exactly. Nothing moved during 20
seconds of idling. Looks and units show their state by shape and not only by color.

## Classic Mac OS (source only)

- Menus have check marks, dimming and Command equivalents. Plain Q and Escape do not quit.
- Escape hides the controls list and closes Find. It does not leave Measure; `M` and the menu do.
- Looks, unit buttons and Find's list and tabs are drawn by hand, not as system controls. Preferences
  answers only the pointer.
- The globe's double-click time is fixed at 400 ms. Find uses the reader's own setting (`GetDblTime`).
- There are no direction buttons, so turning the globe by pointer needs a drag or a double-click.

## How it was measured

- **Keys:** real key presses through XTEST, with and without the openbox window manager. A separate check
  confirmed that keys arrived, that captures of a settled view were equal, and that a real change
  was seen. `tests/x11_live_keys.py` in #480 is the kept form of this script.
- **Label contrast:** each view was captured with names on and off. Pixels that turned black were compared
  with the ground beneath by WCAG relative luminance. The white shadow was ignored, so the figures overstate
  the weakness where the shadow helps.
- **Color vision:** the Machado simulation matrices, applied to captures at 24-bit color.
- **Markers:** projected positions of all cities on the visible side, at each city's own center.
- **Accessibility bus:** a private session bus, with the GTK program as the control.

## Limits

- No person with a disability took part. No screen reader was used to operate the program.
- Classic was not run, in an emulator or on hardware. NetBSD was not run.
- One window manager. No display of 16 bits or fewer was measured.
- Color-vision results are simulations.
