"""Tests of recorder/check_replay.py on synthetic replays. Run: python3 -m unittest discover tests"""
import json
import os
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
CHECK = os.path.join(HERE, "..", "recorder", "check_replay.py")


def good():
    rows = ["0" * 10 for _ in range(10)]
    frames = [{"a": 0, "t": 0.5 * i, "x": i % 10, "y": 2, "hp": 55, "mhp": 55, "mp": 10, "mmp": 10, "xp": 0, "lvl": 1, "mon": []}
              for i in range(5)]
    return {"v": 2, "meta": {"title": "t", "fps": 25},
            "areas": [{"id": 1, "area": "Test", "origin": [0, 0], "w": 10, "h": 10, "rows": rows, "marks": []}],
            "frames": frames, "events": [{"t": 2.0, "a": 0, "k": "done", "name": "end"}]}


def run_check(path):
    return subprocess.run([sys.executable, CHECK, path], capture_output=True, text=True)


def run(d):
    with tempfile.NamedTemporaryFile("w", suffix=".json", delete=False, encoding="utf-8") as f:
        json.dump(d, f, ensure_ascii=False)
    try:
        return run_check(f.name)
    finally:
        os.unlink(f.name)


class CheckReplay(unittest.TestCase):
    def test_good(self):
        r = run(good())
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("CHECK OK", r.stdout)

    def test_non_ascii_names(self):
        d = good()
        d["areas"][0]["area"] = "Lune de sang été"
        self.assertEqual(run(d).returncode, 0)

    def test_bad_rows(self):
        d = good()
        d["areas"][0]["rows"][0] = "0"
        self.assertNotEqual(run(d).returncode, 0)

    def test_frames_in_walls(self):
        d = good()
        d["areas"][0]["rows"] = ["1" * 10 for _ in range(10)]
        self.assertNotEqual(run(d).returncode, 0)

    def test_unknown_area(self):
        d = good()
        d["frames"][1]["a"] = 3
        self.assertNotEqual(run(d).returncode, 0)

    def test_not_json(self):
        with tempfile.NamedTemporaryFile("w", suffix=".json", delete=False) as f:
            f.write("{")
        try:
            self.assertNotEqual(run_check(f.name).returncode, 0)
        finally:
            os.unlink(f.name)

    def test_loot_requirement(self):
        d = good()
        d["events"] += [{"t": 1.0, "a": 0, "k": "loot", "item": "Item", "q": q} for q in (2, 4, 6)]
        with tempfile.NamedTemporaryFile("w", suffix=".json", delete=False, encoding="utf-8") as f:
            json.dump(d, f)
        try:
            ok = subprocess.run([sys.executable, CHECK, f.name, "--loot", "3"], capture_output=True, text=True)
            self.assertEqual(ok.returncode, 0, ok.stderr)
            self.assertIn("qualities [2, 4, 6]", ok.stdout)
            bad = subprocess.run([sys.executable, CHECK, f.name, "--loot", "4"], capture_output=True, text=True)
            self.assertNotEqual(bad.returncode, 0)
        finally:
            os.unlink(f.name)

    def check_with(self, d, *args):
        with tempfile.NamedTemporaryFile("w", suffix=".json", delete=False, encoding="utf-8") as f:
            json.dump(d, f)
        try:
            return subprocess.run([sys.executable, CHECK, f.name, *args], capture_output=True, text=True)
        finally:
            os.unlink(f.name)

    def test_gold_requirement_and_item_names(self):
        d = good()
        d["events"] += [{"t": 1.0, "a": 0, "k": "gold", "amount": 12}, {"t": 1.5, "a": 0, "k": "loot", "item": "Boots", "q": 2}]
        ok = self.check_with(d, "--gold", "1")
        self.assertEqual(ok.returncode, 0, ok.stdout + ok.stderr)
        self.assertIn("gold: 1 pickups, 12 in all", ok.stdout)
        self.assertIn("items picked up: Boots", ok.stdout)
        self.assertNotEqual(self.check_with(d, "--gold", "2").returncode, 0)

    def test_runs_requirement(self):
        d = good()
        ev = []
        for run, t0 in ((1, 0.0), (2, 10.0)):
            ev.append({"t": t0, "a": 0, "k": "join", "name": "Joined game %d of 2" % run})
            ev += [{"t": t0 + 1 + i, "a": 0, "k": "kill", "type": "M", "xp": 5, "x": 1, "y": 1} for i in range(3)]
            if run == 1:
                ev.append({"t": 9.0, "a": 0, "k": "exit", "name": "Left game 1 of 2"})
        d["events"] = ev
        ok = self.check_with(d, "--runs", "2", "--kills", "3")
        self.assertEqual(ok.returncode, 0, ok.stdout + ok.stderr)
        self.assertIn("kills per game [3, 3]", ok.stdout)
        self.assertNotEqual(self.check_with(d, "--runs", "3").returncode, 0)  # a game is missing
        self.assertNotEqual(self.check_with(d, "--runs", "2", "--kills", "4").returncode, 0)  # too few kills
        d["events"] = [e for e in ev if e["k"] != "exit"]
        self.assertNotEqual(self.check_with(d, "--runs", "2").returncode, 0)  # the first game was never left

    def test_replay_written_by_the_cpp_writer(self):
        """tests/unit_tests writes a replay with the recorder's own writer when given a path."""
        path = os.environ.get("REPLAY_FROM_UNIT_TESTS")
        if not path:
            self.skipTest("set by scripts/test.sh after the C++ unit tests ran")
        r = run_check(path)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)



BANK = os.path.join(HERE, "..", "replays")


class ReplayBank(unittest.TestCase):
    """The replays of replays/ are valid, small, and hold no names or map taken from the game files."""

    def files(self):
        names = sorted(n for n in os.listdir(BANK) if n.endswith(".json"))
        self.assertEqual([n[:-5] for n in names], ["Barbarian", "LootDemo", "LootRun", "Necromancer", "RunsDemo", "Sorceress"])
        return [os.path.join(BANK, n) for n in names]

    def test_valid_and_small(self):
        for path in self.files():
            self.assertLess(os.path.getsize(path), 200000, path)
            r = run_check(path)
            self.assertEqual(r.returncode, 0, path + r.stdout + r.stderr)

    def test_loot_demo_has_important_items(self):
        with open(os.path.join(BANK, "LootDemo.json"), encoding="utf-8") as f:
            d = json.load(f)
        qualities = [e["q"] for e in d["events"] if e["k"] == "loot"]
        self.assertGreaterEqual(len(qualities), 5)
        self.assertTrue(any(5 <= q <= 8 for q in qualities), "the demo needs set, rare, unique or crafted items")
        self.assertTrue(any(q < 5 for q in qualities), "the demo needs items the filter hides")

    def test_runs_demo_has_two_games_of_ten_kills(self):
        r = subprocess.run([sys.executable, CHECK, os.path.join(BANK, "RunsDemo.json"), "--runs", "2", "--kills", "10"],
                           capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)

    def test_loot_run_has_drops_and_gold(self):
        r = subprocess.run([sys.executable, CHECK, os.path.join(BANK, "LootRun.json"), "--loot", "2", "--gold", "1"],
                           capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)

    def test_no_game_names_and_corridor_maps(self):
        for path in self.files():
            with open(path, encoding="utf-8") as f:
                d = json.load(f)
            self.assertEqual(d["v"], 2)
            for a in d["areas"]:
                self.assertRegex(a["area"], r"^Area [0-9]+$")
                for m in a["marks"]:
                    self.assertRegex(m["label"], r"^(Spawn|Arrival|To Area [0-9]+)$")
                walkable = sum(row.count("0") for row in a["rows"])
                self.assertLess(walkable, 0.8 * a["w"] * a["h"], "the map of %s looks like a real level" % path)
            for fr in d["frames"]:
                for mon in fr["mon"]:
                    self.assertRegex(mon[1], r"^Monster [0-9]+$")
            for e in d["events"]:
                if e["k"] == "kill":
                    self.assertRegex(e["type"], r"^Monster [0-9]+$")
                if e["k"] == "loot":
                    self.assertEqual(e["item"], "Item")
                if e["k"] in ("area", "leave"):
                    self.assertRegex(e["name"], r"^Area [0-9]+$")


if __name__ == "__main__":
    unittest.main()
