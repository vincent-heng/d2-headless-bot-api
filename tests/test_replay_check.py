"""Checks recorder.py `check` on a tiny synthetic replay and on two broken ones. Run: python3 -m unittest discover tests"""
import json, os, subprocess, sys, tempfile, unittest

CHECK = os.path.join(os.path.dirname(__file__), "..", "recorder", "recorder.py")


def good():
    rows = ["0" * 10 for _ in range(10)]
    frames = [{"a": 0, "t": 0.5 * i, "x": i % 10, "y": 2, "hp": 55, "mhp": 55, "mp": 10, "mmp": 10, "xp": 0, "lvl": 1, "mon": []} for i in range(5)]
    return {"v": 2, "meta": {"title": "t", "fps": 25},
            "areas": [{"id": 1, "area": "Test", "origin": [0, 0], "w": 10, "h": 10, "rows": rows, "marks": []}],
            "frames": frames, "events": [{"t": 2.0, "a": 0, "k": "done", "name": "end"}]}


def run(d):
    with tempfile.NamedTemporaryFile("w", suffix=".json", delete=False) as f:
        json.dump(d, f)
    try:
        return subprocess.run([sys.executable, CHECK, "check", f.name], capture_output=True, text=True)
    finally:
        os.unlink(f.name)


class T(unittest.TestCase):
    def test_good(self):
        r = run(good()); self.assertEqual(r.returncode, 0, r.stderr); self.assertIn("CHECK OK", r.stdout)

    def test_bad_rows(self):
        d = good(); d["areas"][0]["rows"][0] = "0"
        self.assertNotEqual(run(d).returncode, 0)

    def test_frames_in_walls(self):
        d = good(); d["areas"][0]["rows"] = ["1" * 10 for _ in range(10)]
        self.assertNotEqual(run(d).returncode, 0)


if __name__ == "__main__":
    unittest.main()
