"""The replay viewer's logic (viewer/replay_core.js) run in node. Skipped without node.

Regression: playback rewound by a few seconds at every live refresh. The live page refetched the replay every 5-10 s and,
when the data arrived, put the playhead back where it was when the request LEFT (speed x fetch time earlier): 20x playback
and a 1.5 s fetch of all games meant a 30 s jump backwards at every refresh. Now a refresh never moves the playhead."""
import json
import os
import shutil
import subprocess
import unittest

CORE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "viewer", "replay_core.js")

SCRIPT = r"""
const RC = require(require("path").resolve(process.argv[1]));
const out = {};

// 1. A live refresh while playing at 20x with a slow fetch: the playhead must be where the player is when the data lands.
{
  const p = new RC.Playback({ live: true, speed: 20 });
  p.start(100); p.seek(40); p.playing = true;
  const timeAtRequest = p.time;
  for (let i = 0; i < 90; i++) p.advance(1 / 60);          // 1.5 s of fetch at 20x = 30 game seconds
  const beforeArrival = p.time;
  p.update(160);                                             // the data arrives
  out.refresh = { requestTime: timeAtRequest, beforeArrival, after: p.time, duration: p.duration, playing: p.playing };
}
// 2. Following the live edge: still at the edge after new data, and still playing.
{
  const p = new RC.Playback({ live: true, speed: 1 });
  p.start(100); p.playing = true;
  p.advance(0.5); p.update(110); p.advance(0.5);
  for (let i = 0; i < 20; i++) p.advance(0.25);       // 5 s later it has caught up with the 10 s of new data, never jumping
  const q = new RC.Playback({ live: true, speed: 1 }); q.start(100); q.seek(60); q.playing = true; q.update(110); q.advance(1);
  out.edge = { time: p.time, following: p.following, playing: p.playing, behind: q.time };
}
// 3. A shorter replay clamps instead of overflowing; a recorded replay stops at its end, a live one keeps going.
{
  const p = new RC.Playback({ live: false, speed: 5 });
  p.start(100); p.seek(90); p.playing = true; p.update(50);
  const clamped = p.time;
  p.advance(10);
  const l = new RC.Playback({ live: true, speed: 5 }); l.start(10); l.playing = true; l.advance(10);
  out.end = { clamped, stopped: !p.playing, liveKeepsPlaying: l.playing };
}
// 4. The window of games slid (oldest game dropped): the playhead follows its game, not its number of seconds.
{
  const before = [{ t: 0, episode: 5 }, { t: 100, episode: 6 }, { t: 250, episode: 7 }];
  const after = [{ t: 0, episode: 6 }, { t: 150, episode: 7 }, { t: 220, episode: 8 }];
  const p = new RC.Playback({ live: false, speed: 1 });
  p.start(400); p.seek(130);                                 // 30 s into game 6
  const anchor = RC.anchorAt(before, p.time);
  p.update(300, RC.anchorTime(anchor, after));
  const gone = RC.anchorTime({ episode: 1, offset: 3 }, after);
  out.slide = { time: p.time, gone };
}
// 5. Discovery: a cell is drawn from the moment the character was within reach, never before; walls hug the floor.
{
  const rows = []; for (let y = 0; y < 60; y++) rows.push(y >= 25 && y < 28 ? "0".repeat(60) : "1".repeat(60));
  const m = RC.buildArea({ w: 60, h: 60, rows, origin: [100, 200] }, [{ t: 0, x: 5, y: 26 }, { t: 10, x: 40, y: 26 }]);
  out.map = { near: m.disc[26 * 60 + 5], far: m.disc[26 * 60 + 40], farOnly: m.disc[26 * 60 + 30], gap: m.disc[26 * 60 + 22], blocked: m.disc[0], walls: m.walls.length / 5, origin: [m.ox, m.oy] };
}
// 6. Wording: nothing internal reaches the page.
{
  out.words = {
    warp: RC.markInfo({ k: "exit", label: "Warp 0", x: 1, y: 1 }),
    to: RC.markInfo({ k: "exit", label: "To Blood Moor" }),
    spawn: RC.markInfo({ k: "spawn", label: "Spawn" }),
    kill: RC.describe({ k: "kill", type: "Zombie", xp: 33 }).text,
    loot: RC.describe({ k: "loot", item: "Boots", q: 7 }).text,
    exit: RC.describe({ k: "exit", name: "stop command" }).text,
    done: RC.describe({ k: "done", name: "Run over (SoloPlay.js, mlvl 7)" }).text,
    title: RC.pageTitle({ title: "Hero episode 4" }),
  };
  out.palette = [RC.paletteFor("Blood Moor")[0], RC.paletteFor("Rogue Encampment")[0], RC.paletteFor("Somewhere")[0]];
}
console.log(JSON.stringify(out));
"""


@unittest.skipUnless(shutil.which("node"), "node not found")
class ViewerCoreTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        run = subprocess.run(["node", "-e", SCRIPT, os.path.relpath(CORE)], capture_output=True, text=True, timeout=30)
        assert run.returncode == 0, run.stderr
        cls.out = json.loads(run.stdout.strip().splitlines()[-1])

    def test_live_refresh_never_rewinds(self):
        r = self.out["refresh"]
        self.assertGreater(r["beforeArrival"], r["requestTime"] + 25)      # the clock really ran during the fetch
        self.assertAlmostEqual(r["after"], r["beforeArrival"], places=6)  # and the refresh did not move it
        self.assertEqual((r["duration"], r["playing"]), (160, True))

    def test_live_edge_follows_new_data_and_a_viewer_behind_stays_behind(self):
        e = self.out["edge"]      # at the edge when 10 s of new data lands: follow it (a live page used to stay behind the data)
        self.assertTrue(e["playing"] and e["following"])
        self.assertTrue(108.5 < e["time"] <= 110)      # caught up (the gap shrinks by a third every second), no jump
        self.assertEqual(e["behind"], 61)       # someone who scrubbed back is not dragged to the end

    def test_end_of_replay(self):
        e = self.out["end"]
        self.assertEqual(e["clamped"], 50)
        self.assertTrue(e["stopped"])
        self.assertTrue(e["liveKeepsPlaying"])

    def test_sliding_window_keeps_the_game(self):
        self.assertEqual(self.out["slide"]["time"], 30)       # game 6 moved from 100 to 0: still 30 s into it
        self.assertIsNone(self.out["slide"]["gone"])

    def test_discovery_and_walls(self):
        m = self.out["map"]
        self.assertEqual(m["near"], 0)
        self.assertEqual(m["far"], 10)
        self.assertEqual(m["farOnly"], 10)       # first within reach of the second frame, not the first
        self.assertIsNone(m["gap"])              # never within reach: not drawn (Infinity serialises as null)
        self.assertIsNone(m["blocked"])          # walls never become floor
        self.assertGreater(m["walls"], 0)
        self.assertEqual(m["origin"], [100, 200])

    def test_player_wording(self):
        w = self.out["words"]
        self.assertEqual(w["warp"]["label"], "Passage")
        self.assertEqual((w["to"]["kind"], w["to"]["label"]), ("exit", "To Blood Moor"))
        self.assertEqual(w["spawn"]["label"], "Start")
        self.assertEqual(w["kill"], "Killed Zombie (+33 xp)")
        self.assertEqual(w["loot"], "Picked up Boots (unique)")
        self.assertEqual(w["title"], "Hero game 4")
        self.assertEqual(w["exit"], "You stopped the game")
        self.assertEqual(w["done"], "Run over")
        for text in json.dumps(self.out).lower().split():
            self.assertNotIn("kolbot", text)
            self.assertNotIn("soloplay", text)

    def test_terrain_wash(self):
        grass, town, other = self.out["palette"]
        self.assertNotEqual(grass, town)
        self.assertNotEqual(other, grass)


if __name__ == "__main__":
    unittest.main()
