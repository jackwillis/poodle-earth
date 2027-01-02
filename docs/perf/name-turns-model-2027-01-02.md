# What names by turns may cost on the G4

A prediction made before any G4 run, 2027-01-02, for the experiment in
[country-labels.md](../design/country-labels.md) (#38). It is not a measurement.

**Prediction.** On a whole globe, choosing names by turns takes 6 to 18 ms on the G4. Today's rule takes 0.8 to 2.3 ms. About
the same number of names is drawn, so drawing them should cost the same.

- **A settled view** chooses names once, so turns add 5 to 16 ms to it once.
- **A drag** chooses names on every fourth frame. That frame gets 5 to 16 ms longer; the average frame 1.4 to 3.9 ms.
- **Close in the cost fades.** With the globe's radius twice the window's height, it is 1.0 to 3.0 ms against 0.6 to 1.6 ms.

## How it is made

Instructions were counted with Callgrind on x86-64 (GCC, `-O2`) around the code that chooses names, with letters of a
fixed width, in a 640x440 pane, at `b983eeb` (384 cities). Each count is the mean of 135 views, every fourth frame of nine turns.

| Instructions for one choice | Default | `1:1` | `1:1:all` |
| --- | ---: | ---: | ---: |
| Drag, whole globe (radius 0.4 of the height) | 378,000 | 2,971,000 | 2,668,000 |
| Drag, radius 1.0 | 260,000 | 1,928,000 | 1,915,000 |
| Settled, whole globe | 413,000 | 2,969,000 | 2,708,000 |
| Settled, radius 2.0 | 270,000 | 496,000 | 488,000 |

More than half of the addition is the test of whose land a spot is on. Text is measured about as often either way: 161 and
164 times on a whole globe.

Two G4 figures in this folder turn a count into time. Packing pixels takes 2.1 ns an instruction (6.8 ms, 3.17 million) and
drawing the moving globe 6.0 ns (18.3 ms, 3.05 million). The range above uses both.

**One check.** At `90dcd43` the same method gives 0.5 to 1.5 ms for a choice on a whole globe. Jack's G4 showed 0.5 and 0.7 ms in two
turns (#346), so the low end is more likely. A third turn showed 13 ms, unexplained. The model cannot predict such a
turn.

**What could make it wrong:** the land test reads far more memory than the code it was checked on, x86-64 and PowerPC counts differ, and
the cost of `TextWidth` is hidden in the calibration.

## The run that would settle it

Two timing builds of one revision, the second with `GLOBE_NAME_TURNS=1,1,0`, each replaying
`tests/classic-replay/names_cost.txt` in the same pane:

```sh
GLOBE_TIMING_TITLE=ON tools/build-os9.sh --floppy
GLOBE_TIMING_TITLE=ON GLOBE_NAME_TURNS=1,1,0 tools/build-os9.sh --floppy
```

The launch record in the log names the setting. Compare `place_us`, the time spent choosing and moving names, between the two. For whole
frames, compare names on minus names off within each log, not the frames of one log with those of the other: the Mac's state may
differ between launches, and the turns with names off in the same launch cancel most of that. Run default, turns, turns, default, so that
a slow drift does not count against one of them.
