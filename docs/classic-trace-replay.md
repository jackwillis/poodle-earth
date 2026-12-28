# Replaying a trace on Classic Mac OS

Timing builds (`GLOBE_TIMING_TITLE=ON tools/build-os9.sh`) can drive themselves (#381): start the
program, and it replays one trace, waits for the picture to settle, quits, and leaves the whole run
in its log. Release builds do not contain this code; `tools/build-os9.sh` fails if one does.

**Status:** host-tested and cross-built. It has not run on Mac OS 9.

## One run

1. Put the trace beside the application, named `PoodleEarth-trace.txt`.
2. Open the application and leave the mouse and keyboard alone. It quits by itself.
3. Copy `PoodleEarth-timing.jsonl` from the same folder to the host.
4. Run `tools/classic_timing_report.py LOG --revision HASH --trace TRACE --last`.

With no trace file the program runs as usual. A trace that is refused is not replayed at all: the
program logs why and quits. If the log cannot be written, nothing is replayed, and the window title
says "log off".

`tools/classic-kit/` packs a timing build, three traces, instructions and the judging scripts into one
kit for a session on a Mac ([how to make it](../tools/classic-kit/README.md)).

## The trace

An ordinary trace (`include/globe/trace.hpp`), up to 32 KB, with any line ends, plus two lines that
only this replay understands:

```text
wait settled TIMEOUT_MS
names country on|off
```

`wait` holds the next line until the shown frame has settled, for at most 1 to 600000 ms. It is not a
trace message, so existing traces keep their meaning, and X11 `--strict-script` refuses a file that
has one. Every replay ends with a final wait of up to 120 seconds, so a trace that must also run on
X11 needs no wait line.

`names` sets the View menu's Country Names, by the menu item's own code, for the comparison below. It
must stand directly between two waits, so the setting changes on a settled frame and no turn starts
before the change is on the screen. Nothing is saved. X11 `--strict-script` refuses it too.

*Settled* means that the refinement finished, its last image was converted and all of its bands were
copied to the window, the settle was logged, and no redraw, update event or pending click is left.
A wait inside a held drag cannot settle, because a held drag withholds the refined image. To pause
there, use a later `tick` line.

- Each message goes out in an event-loop turn of its own, no sooner after the one before than the
  trace recorded, and carries the time it goes out. A slow machine replays late, not in bigger steps.
- `expose` invalidates the globe, so the program receives a real update event.
- `refined`, `elevation` and `key quit` are refused: the program reports the first two itself, and
  the replay does not end early. `resize` is refused too, unless the trace asks for the window check
  below; then it resizes the globe, for sides of 160 to 1200 pixels.
- Times may not run backwards or jump more than 60 seconds.
- A mouse press, a key or a switch to another program ends the replay as interrupted.

## What the log shows

| Record | Fact |
|---|---|
| `replay` | which file was found: size, CRC-32 (after line ends become LF), planned messages and waits, or why it was refused |
| `wait` | that a wait settled or timed out, by the program's own state, how long it took, and where the program had got to: the way the globe faces, its size, the selection, the look and the layers |
| `drag` | one held drag, from press to release: the names setting, the cadence, the frames really drawn, their total and longest time, and the time spent placing and drawing names |
| `replay_end` | completed, timeout or interrupted, with the messages sent and waits settled |
| `quit` | the program left its event loop normally |

The report calls a run complete only if every planned step was done, every wait settled within its
timeout, and the records run unbroken from `launch` to `quit`. With `--trace` the counts and waits
must also be the file's own. A log that contradicts itself (a negative number, time running
backwards) is damaged. Anything short of complete is inconclusive. A complete run does
**not** show that the pixels on the screen were right, that a person would find the motion smooth,
or anything about hover or help, which traces do not carry (#344). A trace can carry
`show night|measure|country_names|city_names on|off`, but the night side follows the clock, so its
picture differs from run to run.

## Did it end up in the right place?

A complete run can still have turned the globe the wrong way or selected the wrong country. Give the
report a host build's `replay_outcome` to check that too:

```sh
tools/classic_timing_report.py LOG --revision HASH --trace TRACE --last --outcome BUILD/replay_outcome
```

`replay_outcome` replays the trace with the same `update()`, catalogs and picking, for a globe of the
size in the log, but with no window and nothing drawn. The report names every wait at which the
program was facing another way, or had another selection, look or layer. A log from before the state
was recorded says "not measured", never "as expected".

X11 prints the same state in `--stats`, and the test `x11_outcome` holds the real X11 program to the
same expected outcome. Agreement shows that a front end passed on its input, resolved its clicks and
has the same data. It cannot show that `update()` is right, because both sides use it.

### What a reader should see

So the traces say that themselves. After a wait, a line that starts with `#=` states one fact:

```
found 3000 place 4 30.044444 31.235833
wait settled 120000
#= centered on 30.044 31.236
#= north up
#= selected Cairo
#= same size as wait 1
```

A replay skips it as a comment, so the same file runs on every front end. Write the facts from a
map, the user guide or a decision, never from the program's output, and only facts that hold in a
window of any size. `tools/replay_expectations.py` lists the ones it knows. The test `replay_outcome`
checks them at four window sizes, and the report's `--outcome` checks them at the size in the log.

| Trace in `tests/classic-replay/` | About |
| --- | --- |
| `journey.txt` | click, turn, Find, zoom, change the map, reset |
| `turning.txt` | keys, wheel and pointer; each way back returns to the same view |
| `finding.txt` | Find from any view gives the same view; what does and does not change the selection |

A new front end needs two things to use them: replay a trace, and print `model_state.hpp` at each
wait. Keep double clicks out: a slow machine may replay the second press too late. None of this looks
at the picture.

## Is the picture in the window right?

Nothing above looks at the window. A trace that starts with the line `check window` makes the
program read its own window back, as one CRC-32 for each row of the globe, and log the result.
`tests/classic-replay/windows.txt` is such a trace. At these moments:

- at every settled wait;
- at every `expose`, once the picture is held still or has settled: it reads the window, paints the
  globe black, reads again, asks Mac OS for an update event as an uncovered window would, and reads
  after the program has answered it;
- around a Find choice: before it, and after the program's answer, while the new view's render is
  still owed. The picture must not have changed yet: the old view must not get the new outline (#421).

Two builds are judged together: the candidate, and a baseline known to be right with the same check in
it. Replay the trace in both on the same machine, at the same depth and window size. Then:

```sh
tools/classic_window_check.py LOG --revision HASH --baseline OLD_LOG --baseline-revision HASH \
    --trace tests/classic-replay/windows.txt
```

All of these are required, and both hashes must be whole.

- **Every scenario must be there.** Each reading names the trace line that asked for it. The tool works
  out from the trace which readings there must be, and gives no verdict if one is missing, doubled,
  out of order, not held when it should be, or of the wrong size. That holds when both logs lack the
  same one, too. Only the approved `windows.txt` is judged; the tool holds its SHA-256.
- **The reading must see the window.** Painting the globe black must change nearly every row.
- **Every picture must be the same in both builds.** The tool has no option to accept a difference.

| Question | Answered by |
|---|---|
| Did the front end pass on its input and end in the state the shared code gives? | `--outcome` |
| Is that shared state itself right? | the `#=` facts, written by hand |
| Did the window keep or regain the picture it had, or show the same picture as another build? | the window check |
| Is it fast? | the timing records of a run **without** `check window`, on a Mac |
| Does it look and feel right? | a person |

**What an accepted log does not show.** The window is read at 25 moments, not watched. A flicker
between two readings, a picture that comes late but before the next wait, or a wrong frame during
ordinary dragging would pass. A mistake that both builds make passes too. The colors are compared
after conversion to 16 bits, so a smaller difference on a deeper screen is not seen. The menu bar, the
sidebar and other windows are not read. The globe is never really covered by another window; the
program is only treated as if it had been.

**Cost.** Only timing builds contain it, and only a trace with `check window` runs it. It keeps about
10 KB of checksums and, during a reading, borrows a strip of 32 rows (about 50 KB for a globe 792
pixels wide). A reading copies the globe from the screen and hides the pointer meanwhile. In the
emulator one took about 95 ms of its own clock; on a Mac it is not measured. Times from such a run
are therefore never performance evidence, and the report says so.

### Without a Mac

```sh
tools/classic_window_rehearsal.py SYSTEMLESS SIT_PACK --candidate BUILD --revision HASH \
    --baseline BUILD --baseline-revision HASH
tests/check_classic_window_faults.py SYSTEMLESS SIT_PACK
```

Both run the real application in Systemless, a free re-implementation of the Toolbox, without a
screen or a person. They need bubblewrap, a Systemless binary (0.146.0 was used; it is not in this
repository) and `tools/sit-pack`, built with Rust. `BUILD` is a `build-os9-floppy` folder of a timing
build. The first command refuses a build that was not made from a clean tree of the revision named.
The second also needs podman for the cross-build. It works on a clone of the last commit, so commit
first; it puts faults into the front end one at a time and requires the check named for each to notice.

Systemless is not Mac OS. A pass shows that our code asks for the right things, not that Mac OS draws
them, and its times mean nothing. It also draws a size box line that the application clips away
(#415). Only the first command accepts that line: in that one row, after an uncover, and the same in
both builds. It runs the emulator itself, so a log from a Mac cannot get this exception. A row is all it
can tell; it cannot prove what drew the line.

## The cost of country names during a drag

`tests/classic-replay/names_cost.txt` measures the incremental cost of enabling country names (#346):
everything the setting adds to a drag frame, not only the drawing of text. It turns the globe nine
times along one path, 60 frames each, in one launch: a warm-up, then four pairs with names off/on,
on/off, off/on and on/off. Judge the log with:

```sh
tools/classic_names_cost.py LOG --revision HASH --trace tests/classic-replay/names_cost.txt
```

A frame's time covers the render, the conversion, the names and the copy to the window. It leaves out
the event loop and the replay itself. The rules were fixed before any native run:

- **Valid evidence:** a complete replay of the approved trace, unchanged (the tool holds its
  SHA-256), and nine drag records with the planned setting, cadence 4, 60 frames, 15 selections of
  names or none, and times that can all be true at once.
- **Pass:** all four differences (mean frame with names on, minus off) are at or below 5 ms.
- **Fail:** all four are above 5 ms.
- **Inconclusive:** mixed differences, incomplete evidence, or names-off means that spread by more
  than 10% of their median. A spread of 2.5 ms or more is flagged even within 10%.
- **Rerun:** the whole experiment, at most once: after incomplete evidence; after an unstable
  baseline, once any outside disturbance is dealt with; and, if wanted, after mixed results, with
  both results reported. If the second is inconclusive too, stop. Never rerun single pairs, drop a
  valid result or change these rules.

These are engineering decision rules, not statistical significance. A complete replay, the budget
verdict and how smooth the motion looks are three separate results; only a person can give the last.
