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

    def test_replay_written_by_the_cpp_writer(self):
        """tests/unit_tests writes a replay with the recorder's own writer when given a path."""
        path = os.environ.get("REPLAY_FROM_UNIT_TESTS")
        if not path:
            self.skipTest("set by scripts/test.sh after the C++ unit tests ran")
        r = run_check(path)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)


if __name__ == "__main__":
    unittest.main()
