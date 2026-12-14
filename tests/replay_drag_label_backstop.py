# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""Run the #346 opt-in host replay under tests/xvfb_run.py and save its raw data."""

import argparse
import csv
import itertools
import math
import statistics
import subprocess
from pathlib import Path

POLICIES = ("sticky", "cadence4", "backstop")
# Latitude, initial longitude, radius (px), degrees west over the same 1.6 s path.
TURNS = {"crowded": (42, 42, 210, 65), "limb": (8, 75, 210, 162)}
STEPS = {
    "regular": (16,),
    "slow": (80,),
    "irregular": (40, 135, 20, 20, 95, 20, 105, 30, 18, 170, 21, 55, 40),
}
END = 1600
RELEASE = END + 500


def samples(turn, schedule):
    lat, lon, radius, degrees = TURNS[turn]
    rows = [f"{lat},{lon},{radius},{RELEASE}"]
    ms = 0
    steps = itertools.cycle(STEPS[schedule])
    while True:
        # Motion starts just outside drag slop. Turntable increments are additive,
        # so every schedule samples the same north-up camera path.
        x = 320 + 5 + radius * math.radians(degrees * ms / END)
        rows.append(f"{ms},{x:.10f},240")
        if ms == END:
            return "\n".join(rows) + "\n"
        ms = min(ms + next(steps), END)


def load_rows(filename):
    with filename.open() as file:
        rows = list(csv.DictReader(file))
    assert rows[-1]["event"] == "pause" and rows[-1]["work"] == "none", filename
    assert int(rows[-1]["ms"]) == RELEASE, filename
    for row in rows[:-1]:
        assert row["event"] == "move", filename
        row["ms"] = int(row["ms"])
        for field in ("shown", "shadow", "alone", "front", "no_dots", "attachable"):
            row[field] = {int(i) for i in row[field].split(";") if i}
        for field in ("lat", "lon", "full_us", "attach_us", "frame_us"):
            row[field] = float(row[field])
    return rows[:-1]


def signature(rows):
    return [(r["ms"], r["lat"], r["lon"], r["work"], r["shown"]) for r in rows]


def verify_triggers(rows, policy, turn, suppress_elapsed):
    last_ms = 0
    last_index = 0
    start_lat, start_lon, radius, degrees = TURNS[turn]
    for i, row in enumerate(rows):
        ms = row["ms"]
        expected_lon = start_lon - math.degrees(5 / radius) - degrees * ms / END
        assert abs(row["lat"] - start_lat) < 1e-7 and abs(row["lon"] - expected_lon) < 1e-7, row
        if i == 0 or policy == "sticky" or i - last_index == 4:
            expected = "full"
        elif policy == "backstop" and ms - last_ms >= 150:
            expected = "elapsed"
        else:
            expected = "attach"
        assert row["work"] == expected, (turn, policy, ms, row["work"], expected, suppress_elapsed)
        if expected != "attach":
            last_index, last_ms = i, ms


def churn(rows):
    contested = limb = dots = blink = gap = 0
    for before, after in zip(rows, rows[1:]):
        fits = after["attachable"] if after["work"] == "attach" else after["no_dots"]
        for name in before["shown"] - after["shown"]:
            if name not in fits:
                # The fixed pane contains the whole projected globe.
                limb += 1
            elif after["work"] != "attach" and name not in after["alone"]:
                dots += 1
            else:
                contested += 1
    for name in set.union(*(r["shown"] for r in rows)):
        shown = [name in r["shown"] for r in rows]
        runs = [(visible, list(group)) for visible, group in itertools.groupby(range(len(rows)), shown.__getitem__)]
        for visible, indexes in runs[1:-1]:
            if len(indexes) > 3:
                continue
            if visible and name in rows[indexes[-1] + 1]["alone"]:
                blink += 1
            if not visible and all(name in rows[i]["alone"] for i in indexes):
                gap += 1
    return contested, limb, dots, blink, gap


def reference_entries(reference):
    seen = reference[0]["shown"].copy()
    for i, row in enumerate(reference[1:], 1):
        yield from ((name, i) for name in sorted(row["shown"] - seen))
        seen.update(row["shown"])


def entry_details(reference, rows):
    for name, i in reference_entries(reference):
        onset = rows[i]["ms"]
        wait = next((r["ms"] - onset for r in rows[i:] if name in r["shown"]), None)
        ever = any(name in r["shown"] for r in rows)
        why = "shown"
        if wait != 0:
            why = "skipped-admissible" if name in rows[i]["shadow"] else "loses-selection"
        yield name, onset, wait, ever, why


def write_metrics(output, cases):
    with (output / "entries.csv").open("w", newline="") as file:
        writer = csv.writer(file)
        writer.writerow(("turn", "schedule", "policy", "id", "reference_ms", "wait_ms",
                         "ever_shown_before_release", "onset"))
        print("turn schedule policy entries late missed never p50_late p95_late max_late "
              "admissible loses absent_while_alone contested limb dots blinks gaps full attach")
        for (turn, schedule), policies in cases.items():
            for policy, rows in policies.items():
                details = list(entry_details(policies["sticky"], rows))
                writer.writerows((turn, schedule, policy, *entry) for entry in details)
                late = sorted(d[2] for d in details if d[2] is not None and d[2] > 0)
                missed = sum(d[2] is None for d in details)
                alone = sum(len(r["alone"] - r["shown"]) for r in rows)
                print(turn, schedule, policy, len(details), len(late), missed,
                      sum(not d[3] for d in details),
                      statistics.median(late) if late else 0,
                      late[math.ceil(.95 * len(late)) - 1] if late else 0, max(late, default=0),
                      sum(d[4] == "skipped-admissible" for d in details),
                      sum(d[4] == "loses-selection" for d in details), alone, *churn(rows),
                      sum(r["work"] != "attach" for r in rows),
                      sum(r["work"] == "attach" for r in rows))


def run(args):
    args.output.mkdir(parents=True, exist_ok=True)
    cases = {}
    for turn, schedule in itertools.product(TURNS, STEPS):
        fixture = args.output / f"{turn}-{schedule}.csv"
        fixture.write_text(samples(turn, schedule))
        cases[turn, schedule] = {}
    # Change order in each repetition. Six permutations balance position and adjacency.
    orders = tuple(tuple(POLICIES[i] for i in order) for order in
                   ((0, 1, 2), (2, 1, 0), (1, 2, 0), (0, 2, 1), (2, 0, 1), (1, 0, 2)))
    for repeat, order in enumerate(orders[:args.repetitions], 1):
        for (turn, schedule), policies in cases.items():
            fixture = args.output / f"{turn}-{schedule}.csv"
            for policy in order:
                filename = args.output / f"{turn}-{schedule}-{policy}-{repeat}.csv"
                arm = "cadence4" if args.suppress_elapsed and policy == "backstop" else policy
                with fixture.open() as source, filename.open("w") as result:
                    subprocess.run([args.probe, args.mode, arm], stdin=source, stdout=result,
                                   check=True)
                rows = load_rows(filename)
                verify_triggers(rows, policy, turn, args.suppress_elapsed)
                if policy in policies:
                    assert signature(rows) == signature(policies[policy]), filename
                policies[policy] = rows
                if args.mode == "frames":
                    expected = load_rows(args.match / f"{turn}-{schedule}-{policy}-1.csv")
                    assert signature(rows) == signature(expected), filename
    for turn in TURNS:
        irregular = cases[turn, "irregular"]
        assert [r["work"] for r in irregular["cadence4"][:5]] == [
            "full", "attach", "attach", "attach", "full"]
        assert [r["work"] for r in irregular["backstop"][:5]] == [
            "full", "attach", "elapsed", "attach", "attach"]
        regular = cases[turn, "regular"]
        assert signature(regular["cadence4"]) == signature(regular["backstop"])
    if args.mode == "semantic":
        write_metrics(args.output, cases)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("semantic", "frames"))
    parser.add_argument("probe", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--match", type=Path, help="semantic evidence used to verify timed frames")
    parser.add_argument("--repetitions", type=int, choices=range(1, 7), default=6)
    parser.add_argument("--suppress-elapsed", action="store_true", help="sensitivity negative control")
    args = parser.parse_args()
    if args.mode == "frames" and args.match is None:
        parser.error("frames requires --match to check its samples against the semantic replay")
    run(args)


if __name__ == "__main__":
    main()
