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

## The trace

An ordinary trace (`include/globe/trace.hpp`), up to 32 KB, with any line ends, plus one line that
only this replay understands:

```text
wait settled TIMEOUT_MS
```

It holds the next line until the shown frame has settled, for at most 1 to 600000 ms. It is not a
trace message, so existing traces keep their meaning, and X11 `--strict-script` refuses a file that
has one. Every replay ends with a final wait of up to 120 seconds, so a trace that must also run on
X11 needs no wait line.

*Settled* means that the refinement finished, its last image was converted and all of its bands were
copied to the window, the settle was logged, and no redraw, update event or pending click is left.
A wait inside a held drag cannot settle, because a held drag withholds the refined image. To pause
there, use a later `tick` line.

- Each message goes out in an event-loop turn of its own, no sooner after the one before than the
  trace recorded, and carries the time it goes out. A slow machine replays late, not in bigger steps.
- `expose` invalidates the globe, so the program receives a real update event.
- `refined`, `elevation`, `resize` and `key quit` are refused: the program reports the first two
  itself, and the replay does not resize the window or end early.
- Times may not run backwards or jump more than 60 seconds.
- A mouse press, a key or a switch to another program ends the replay as interrupted.

## What the log shows

| Record | Fact |
|---|---|
| `replay` | which file was found: size, CRC-32 (after line ends become LF), planned messages and waits, or why it was refused |
| `wait` | that a wait settled or timed out, by the program's own state, and how long it took |
| `replay_end` | completed, timeout or interrupted, with the messages sent and waits settled |
| `quit` | the program left its event loop normally |

The report calls a run complete only if every planned step was done, every wait settled, and the
records run unbroken from `launch` to `quit`. Anything else is inconclusive. A complete run does
**not** show that the pixels on the screen were right, that a person would find the motion smooth,
or anything about night mode, measuring, hover or help, which traces do not carry (#344).
