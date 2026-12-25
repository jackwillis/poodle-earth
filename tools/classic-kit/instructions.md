# Poodle Earth: one short Mac OS 9 session, build @REV@

This is a timing build of @FULL@, not a release. It takes about 10 minutes, mostly waiting. The owner answers a few yes/no questions; the program logs everything else.

## Steps
1. On the host: `sha256sum -c SHA256SUMS`
2. Copy the four files in `send-to-mac/` to the Mac's hard disk and expand each. If one does not make its own folder, make one for it. Never mix two runs in one folder.
3. Do runs 1 to 4 in order. Each folder has "Read me first". If run 1 does not quit by itself, skip runs 2 and 3.
4. Copy back `PoodleEarth-timing.jsonl` from runs 1, 2 and 3 as `returned/1.jsonl`, `returned/2.jsonl` and `returned/3.jsonl`. Fill in `returned/ANSWERS.txt`.
5. On the host: `./check-returned.sh`

Use the same memory partition, screen size and colours for every run. The log records all three.

## What each run can show

| Run | Can show | Cannot show |
|---|---|---|
| 1 smoke | The replay, settle, log and quit path works on this Mac | That the picture is right |
| 2 held globe | By eye: an uncover during a hold does not swap in the half-finished globe; how release looks (#267) | That covered pixels are restored: a replayed uncover damages nothing |
| 3 names cost | The frame cost of country names during a drag, on this Mac (#346) | That dragging feels good: a cost under 5 ms says nothing about total latency |
| 4 cover, by hand | Really covered pixels are restored (#267) | The same during a hold: covering the globe takes the mouse that holds it |

## Expected output of check-returned.sh
    run 1 replay: complete
    run 2 replay: complete
    run 3 replay: complete
    run 3 names budget: pass, FAIL or INCONCLUSIVE, see returned/3-names-cost.md

## Rules, fixed before the session
Replay completeness, measured cost and visual acceptance are separate. None implies another.

**Completeness (runs 1, 2 and 3; the script decides).** The right build and trace, every step sent, every wait settled, and an unbroken log from launch to quit that does not contradict itself. Anything less is inconclusive.

**Names cost (run 3; the script decides).** Mean frame time with names on minus off, in four matched pairs after a warm-up.
- Pass: all four differences are at or below 5 ms per frame. Fail: all four are above 5 ms.
- Inconclusive: mixed differences, incomplete evidence, or names-off means that spread by more than 10% of their median. A spread of 2.5 ms or more is flagged even within 10%.
- Rerun the whole of run 3, at most once: after incomplete evidence; after an unstable baseline, once any outside disturbance is dealt with; and, if wanted, after mixed results, keeping both. If the second is inconclusive too, stop. Never rerun single pairs or drop a valid result.

These are engineering rules, not statistical significance.

**Visual (runs 2 and 4; the owner decides).** Run 2 counts only if its replay is complete. Pass: yes to Q1 to Q4. Fail: a "no" that a second run shows again. Inconclusive: "not sure", or two runs that disagree. The thin line (Q3b, Q4b) is recorded apart so that it hides nothing else.

## The emulator
`emulator/run.sh PATH_TO_SYSTEMLESS` runs archives 1 to 3 in [Systemless](https://github.com/benletchford/systemless), which needs no Apple software. It can show that the archives open and that the application replays each trace, settles, writes its log and quits. It shows nothing about Mac OS 9 itself, real QuickDraw, speed or memory. Never put its logs in `returned/`.

Systemless 0.146.0 to 0.149.0 draws the thin line whatever the application does, because its PowerPC `DrawGrowIcon` ignores the window's clip.
