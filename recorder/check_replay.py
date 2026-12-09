#!/usr/bin/env python3
"""Validates a replay written by the recorder (format v1 or v2, docs/REPLAY_FORMAT.md).

usage: check_replay.py <replay.json> [--loot N]

--loot N also requires at least N loot events that carry an item quality.

Prints a short report and exits 0 when the replay is valid, 1 otherwise. Needs only Python 3.
"""
import json
import os
import sys

MIN_WALKABLE_PCT = 95  # frames must be on a walkable cell of their area
LARGE_GRID = 300       # warn above this size: the viewer still works, but the area was probably merged wrongly


def validate(d, min_loot=0):
    """Returns (errors, report lines) for a parsed replay."""
    err = []
    frames, events = d.get("frames") or [], d.get("events") or []
    areas = d.get("areas") or ([d["map"]] if "map" in d else [])
    if d.get("v") not in (1, 2):
        err.append("v is not 1 or 2")
    if not areas:
        err.append("no area")
    for a in areas:
        rows, w, h = a.get("rows", []), a.get("w", 0), a.get("h", 0)
        if len(rows) != h or any(len(r) != w for r in rows):
            err.append("rows of %s are not %d wide and %d high" % (a.get("area"), w, h))
    if not frames:
        err.append("no frames")
    if any(frames[i]["t"] > frames[i + 1]["t"] for i in range(len(frames) - 1)):
        err.append("frames are not sorted by t")
    if any(not 0 <= f.get("a", 0) < len(areas) for f in frames):
        err.append("frame with an unknown area")
    if any(not 0 <= e.get("a", 0) < len(areas) for e in events):
        err.append("event with an unknown area")
    pct = 0.0
    if not err:
        on = 0
        for f in frames:
            a = areas[f.get("a", 0)]
            x, y = int(f["x"]), int(f["y"])
            if 0 <= y < a["h"] and 0 <= x < a["w"] and a["rows"][y][x] == "0":
                on += 1
        pct = 100.0 * on / len(frames)
        if pct < MIN_WALKABLE_PCT:
            err.append("only %.1f%% of frames are on a walkable cell (need %d)" % (pct, MIN_WALKABLE_PCT))
    loot = [e for e in events if e.get("k") == "loot" and isinstance(e.get("q"), int) and e["q"] > 0]
    if len(loot) < min_loot:
        err.append("only %d loot events with a quality (need %d)" % (len(loot), min_loot))
    report = []
    for a in areas:
        marks = [(m["k"], m["x"], m["y"]) for m in a.get("marks", [])]
        report.append("area %s: grid %d x %d, marks %s" % (a.get("area"), a.get("w", 0), a.get("h", 0), marks))
        if a.get("w", 0) > LARGE_GRID or a.get("h", 0) > LARGE_GRID:
            report.append("warning: the grid of %s is larger than %d cells in one dimension" % (a.get("area"), LARGE_GRID))
    if loot:
        report.append("loot: %d items, qualities %s" % (len(loot), sorted({e["q"] for e in loot})))
    report.append("replay: %d frames, %d events, %d areas, %.1f%% of frames on walkable cells" % (len(frames), len(events), len(areas), pct))
    return err, report


def main(argv):
    min_loot = 0
    if len(argv) == 4 and argv[2] == "--loot" and argv[3].isdigit():
        min_loot = int(argv[3])
    elif len(argv) != 2:
        sys.exit(__doc__)
    path = argv[1]
    try:
        with open(path, encoding="utf-8") as f:
            d = json.load(f)
    except (OSError, ValueError) as e:
        sys.exit("CHECK FAIL: cannot read %s: %s" % (path, e))
    err, report = validate(d, min_loot)
    print("\n".join(report))
    print("file: %d bytes" % os.path.getsize(path))
    if err:
        sys.exit("CHECK FAIL: " + "; ".join(err))
    print("CHECK OK")


if __name__ == "__main__":
    main(sys.argv)
