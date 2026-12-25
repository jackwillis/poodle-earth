# Night, Measure and name settings in the Model

Status: proposal with a working prototype (#256). It needs the owner's decision before it merges,
because #344 kept this state out of `Model` until there was a concrete need for it.

## What moved

Night, measuring, the measured points and the two name settings lived in `Overlays` and in two
booleans in each front end. Each front end toggled them with its own code, and no trace carried
them. The prototype keeps them in `Model::view`.

- `SetShown{which, on}` changes one setting. It states the result rather than "toggle", so a replay
  does not depend on how the recording program started.
- A click while measuring places a point in `update()`. It used to go through `Effects::pick` into
  `Overlays`.
- `Overlays` and `ShownFrame` receive the settings as an argument, as they already do for
  `Selection`. The argument is required on `ShownFrame::begin`, so a front end cannot forget it.
- Night, Measure and names are not `Command`s, because `Command` also sets the X11 toolbar layout.

Three answers come back in `Effects`:

| Field | Meaning | What the front end does |
| --- | --- | --- |
| `recompose` | night, the points or the highlight changed | compose and show the frame again |
| `relabel` | a name setting changed | draw its native names again |
| `measured` | a measurement finished, or its units changed | show its card |

One `Tick` can both place a point and start a refinement. A front end therefore handles
`recompose` after it has started the job and noted the redraw. Classic handles its highlight earlier
than that today; #421 moves it, and the Classic part here needs the same order.

## Three kinds of state

| Kind | Examples | Where |
| --- | --- | --- |
| What the reader asked for | night, measuring, measured points, names wanted, units, selection | `Model` |
| How it is being shown | quick or full overlays, placed names, names kept after a drag, hover, the card on screen, whether help is open, scratch buffers | `Overlays`, `ShownFrame`, the front end |
| Facts from outside | the time of day, which fonts and packs are available, the pointer position | the front end, which supplies them when it draws |

"Names wanted" can be on while no font is available. The front end combines the two and dims its
menu item. No native resource, clock value or pointer position is in the model.

These settings last for one run. Saving any of them between runs is a separate decision (#49).

## Replay

The trace has one new verb: `show night|measure|country_names|city_names on|off`. `test_lifecycle`
writes each generated session as trace text, parses it, runs it through a new model and checks that
the settings, points, selection and generation are the same.

- The model is rebuilt exactly. The night picture is not, because the sun's position comes from the
  clock at replay time. A replay that must match pixels needs a recorded time or no night.
- `SetPreferences` still has no verb, so a trace does not carry the units of a measurement card.
- The Classic-only line `names country on|off` remains. `show country_names on|off` could replace
  it, but frozen kits use the old line.
- Traces made with a build that has `show` are refused by an older build in strict mode.

## Is it worth it?

For: one rule for each setting instead of one per front end; the settings can be replayed; a third
front end such as FLTK needs only the `SetShown` calls and the three effects.

Against: it changes the menus, keys and card path of both front ends for no change a reader can
see, and the Classic part needs a native check. No current defect requires it.
