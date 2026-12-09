#!/usr/bin/env python3
"""Helpers for the replay recorder (recorder.cpp).

  recorder.py names <out.tsv>     monster and level names from the game tables (patch_d2.mpq, needs `pip install mpyq`; the file is generated locally and never committed)
  recorder.py check <replay.json> validate a replay and print the report; exit 1 on failure
"""
import json
import os
import struct
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))


def read_tbl(data):
    # D2 string table: header, u16 index table, hash nodes of 17 bytes, strings.
    _crc, n, nhash, _ver, _start, _tries, _size = struct.unpack_from("<HHIBIII", data, 0)
    idx = struct.unpack_from("<%dH" % n, data, 21)
    base = 21 + 2 * n
    out = {}
    for i in idx:
        if i == 0xFFFF:
            continue
        _act, _num, _hv, koff, voff, _vlen = struct.unpack_from("<BHIIIH", data, base + 17 * i)
        key = data[koff:data.index(b"\0", koff)].decode("latin1")
        out[key] = data[voff:data.index(b"\0", voff)].decode("latin1")
    return out


def table(data):
    rows = [l.split("\t") for l in data.decode("latin1").splitlines()]
    head = {}
    for i, h in enumerate(rows[0]):
        head.setdefault(h, i)
    return head, rows[1:]


def names(out_path):
    import mpyq
    mpq = os.environ.get("D2_PATCH_MPQ", os.path.join(os.environ.get("D2_MPQ_DIR", os.path.join(ROOT, "game")), "patch_d2.mpq"))
    a = mpyq.MPQArchive(mpq, listfile=False)
    rd = lambda n: a.read_file("data\\" + n)
    strings = read_tbl(rd("local\\lng\\eng\\patchstring.tbl"))
    mh, mrows = table(rd("global\\excel\\MonStats.txt"))
    lh, lrows = table(rd("global\\excel\\Levels.txt"))
    with open(out_path, "w") as f:
        for i, r in enumerate(mrows):
            key = r[mh["NameStr"]] if len(r) > mh["NameStr"] else ""
            if key:
                f.write("m\t%d\t%s\n" % (i, strings.get(key, key)))
        for r in lrows:
            if len(r) > lh["LevelName"] and r[lh["Id"]].isdigit():
                f.write("l\t%s\t%s\n" % (r[lh["Id"]], r[lh["LevelName"]]))


def check(path):
    size = os.path.getsize(path)
    try:
        d = json.load(open(path))
    except Exception as e:
        sys.exit("CHECK FAIL: JSON does not parse: %s" % e)
    err = []
    fr, ev = d.get("frames", []), d.get("events", [])
    areas = d.get("areas") or ([d["map"]] if "map" in d else [])
    if d.get("v") not in (1, 2):
        err.append("v is not 1 or 2")
    if not areas:
        err.append("no map")
    for a in areas:
        if len(a.get("rows", [])) != a.get("h", 0) or any(len(r) != a.get("w", 0) for r in a["rows"]):
            err.append("rows of %s are not %d wide and %d high" % (a.get("area"), a.get("w", 0), a.get("h", 0)))
    if not fr:
        err.append("no frames")
    if any(fr[i]["t"] > fr[i + 1]["t"] for i in range(len(fr) - 1)):
        err.append("frames not sorted by t")
    if any(f.get("a", 0) >= len(areas) for f in fr):
        err.append("frame with unknown area")
    pct = 0
    if not err:
        on = 0
        for f in fr:
            a = areas[f.get("a", 0)]
            if 0 <= f["y"] < a["h"] and 0 <= f["x"] < a["w"] and a["rows"][int(f["y"])][int(f["x"])] == "0":
                on += 1
        pct = 100.0 * on / len(fr)
        if pct < 95:
            err.append("only %.1f%% of frames are on a walkable cell (need 95)" % pct)
    w = max([a.get("w", 0) for a in areas] or [0]); h = max([a.get("h", 0) for a in areas] or [0])
    for a in areas:
        print("area %s: grid %d x %d, marks %s" % (a.get("area"), a.get("w", 0), a.get("h", 0), [(m["k"], m["x"], m["y"]) for m in a.get("marks", [])]))
    print("replay: %d bytes, %d frames, %d events, %d areas, %.1f%% frames on walkable cells" % (size, len(fr), len(ev), len(areas), pct))
    if w > 300 or h > 300:
        print("*** WARNING: GRID IS LARGER THAN 300 IN ONE DIMENSION (%d x %d) ***" % (w, h))
    if err:
        sys.exit("CHECK FAIL: " + "; ".join(err))
    print("CHECK OK")


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "names":
        names(sys.argv[2])
    elif len(sys.argv) == 3 and sys.argv[1] == "check":
        check(sys.argv[2])
    else:
        sys.exit(__doc__)
