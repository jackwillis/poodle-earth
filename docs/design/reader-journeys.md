# Reader journeys

Task scenarios for checking designs and builds. Each says who it stands for, what the reader does,
and what must be true at the end. The end state is stated as meaning, not pixels, so one journey can
check Classic, X11 and later front ends. Front ends may use different widgets and keys. "At the audit"
describes X11 at `5a0312b`, 2026-12-28, unless it says Classic; see the
[audit](../accessibility-audit-2026-12-28.md).

These are engineering scenarios for the [accessibility reference](accessibility.md). They do not replace
sessions with readers who have disabilities. They are not acceptance criteria for any release.

A journey says what a reader should be able to do, so some steps need things the atlas does not have.
Those steps are marked *(proposed)*. They authorize no work; the issue named with them does the deciding.

## 1. Keyboard only: find, look around, let go

For a reader who does not use a pointer.

1. Start the atlas. Open Find. Type `kenya`, press Return.
2. Read the whole information card, including lines below its lower edge.
3. Zoom in ten steps and turn the globe one step each way.
4. Change the look. Hide and show Information *(proposed for X11,
   [#404](https://github.com/jackwillis/poodle-earth/issues/404))*.
5. Clear the selection. Press Escape three times.

**Must be true:** Kenya was selected and its card shown. Every card line could be reached. After a
step, part of the previous view was still on screen. Turning back restored the view. The selection
is empty. The program is still running, and the reader could always tell where typing would go.

**At the audit:** steps 1 and 3 work. The card scrolls only by pointer, nothing on the keyboard clears the
selection, and Escape quits. Pull request #480, on `main` since 2026-12-30, changes the last of these. An action that clears the
selection is proposed for the workspace
([#404](https://github.com/jackwillis/poodle-earth/issues/404)).

## 2. No picture: where is Nairobi?

For a reader with little or no sight, or anyone reading the atlas as text. Allowed: text and
keyboard. Not allowed: color, hover, map markers, "look at the globe".

1. Find Nairobi.
2. Learn which country it is in, and where it lies. *(proposed)*
3. Learn what is near it, with distance and direction. *(proposed)*
4. Go from Nairobi to Kenya, then to a neighbor of Kenya, then back to Nairobi. *(proposed: links between
   places, and Back, [#378](https://github.com/jackwillis/poodle-earth/issues/378))*

**Must be true:** the reader can say that Nairobi is in Kenya, that Mombasa is about 440 km to the
south-east, and name two of Kenya's neighbors. Each answer came from text that says whether it is
a source fact, reviewed, or worked out. Back returned to Nairobi.

**At the audit:** step 1 works for a sighted reader. The card gives coordinates and sources only, and no
front end exposes its text to a screen reader. The installed data holds enough to work out the country,
the nearby cities and the neighbors, but nothing in the program does so and nobody has reviewed the
results. There is no Back and no history. Today a reader returns to Nairobi by finding it again.

## 3. Without color, at low vision

For a reader who confuses red and green, uses a gray display, or needs larger type.

1. View the atlas in gray, then with red-green color-vision simulation.
2. Select a country, then a city. Hover another city. Start Measure.
3. Name the selected place, the hovered place and the active tool.
4. Read ten labels over sea, forest, desert and high ground in each look.
5. Make text larger. *(proposed)*

**Must be true:** the three states differ by shape, position or words. Labels stay readable over every
ground tried. Larger text does not cut anything off.

**At the audit:** a selected city keeps its black-edged pointer. A selected country keeps a dotted fill,
but its outline fades into land. Relief labels are weak over deep sea. Text size is fixed.

## 4. Imprecise hands

For a reader with tremor, a trackball, a head pointer or a small trackpad.

1. Select one city in a crowded region without zooming to the limit.
2. Move the pointer 8 pixels during a click.
3. Turn the globe without holding a button down.
4. Undo an accidental action of each kind: a click on the sea *(proposed)*, a changed look, an entered
   tool.

**Must be true:** the crowded city could be chosen, for example from a list of nearby places. The slip
did not lose the selection. Every accidental action took one obvious step to reverse.

**At the audit:** a slip of 4 pixels turns the globe instead of selecting. A sea click clears the selection
with no way back. X11 has direction buttons; Classic has none.

## 5. Measure between two places, by any input

1. Enter Measure. See and read that it is active.
2. Give the first point as a place (Lagos), the second as a position (0 N, 30 W). *(proposed)*
3. Read the distance and bearing.
4. Start over, then cancel halfway. Leave Measure.

**Must be true:** pointer-only, keyboard-only and Find-only readers get the same result. The tool
said what it was waiting for at each point. Canceling kept the atlas open, the view unchanged and
the earlier selection in place.

**At the audit:** points can only be clicked. On X11 nothing in the window shows that Measure is active.

## 6. Small screen, slow machine

1. Use the atlas on a 640x480 screen with a window manager.
2. Reach every control, open Find, and choose a place.
3. Do it while the map is still refining, and with motion reduced.

**Must be true:** every control can be reached. Find does not cover the place it found. The reader
could tell "still drawing" from "finished" and did not have to wait to act. Nothing essential was
shown only by movement.

**At the audit:** at 640x480 under openbox the toolbar opened entirely below the screen, and only it holds
the switches for country and city names.

## Turning a journey into a test

Record the outcome as facts from shared state: selection, active tool, card text, view center,
whether the program runs. Drive it once by pointer, once by keyboard and once through Find, then
compare the facts. Check looks and focus marks separately, on each front end.
