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
// 2. A live game, 5 minutes, page at 60 images per second, data in parts of `period` s that land with a random network
// delay, and a hole of `outage` s in the middle. What a person sees: speed of the picture, stops, distance to the game.
function live(period, jitter, outage) {
  let seed = 7; const rnd = () => (seed = (seed * 16807) % 2147483647) / 2147483647;
  const p = new RC.Playback({ live: true, speed: 5 });     // a speed picked for another replay must not matter
  const parts = [];
  for (let e = period; e <= 400; e += period) { let at = e + 0.2 + rnd() * jitter; if (outage && at > 200 && at < 200 + outage) at = 200 + outage; parts.push({ s: e - period, e, at }); }
  const open = 100, dt = 1 / 60, before = parts.filter((x) => x.at <= open && x.at > open - 90);
  for (const x of before) p.clock.note(x.e, x.at, x.s);
  p.start(before[before.length - 1].e, null, open); p.playing = true;
  let i = parts.findIndex((x) => x.at > open), maxRate = 0, minRate = 9, still = 0, stillLate = 0, lag = 0, back = 0;
  for (let now = open; now < 395; now += dt) {
    while (i < parts.length && parts[i].at <= now) { p.clock.note(parts[i].e, now, parts[i].s); p.update(parts[i].e); i++; }
    const t0 = p.time; p.advance(dt, now);
    const rate = (p.time - t0) / dt;
    if (rate < 0) back++;
    if (rate === 0) { still += dt; if (now > 300) stillLate += dt; } else { maxRate = Math.max(maxRate, rate); if (p.time < p.duration) minRate = Math.min(minRate, rate); }
    if (now > 300 || !outage) lag = Math.max(lag, now - p.time);
  }
  return { maxRate, minRate, still, stillLate, lag, back, following: p.following };
}
out.live = { smooth: live(2, 0.1, 0), jitter: live(2, 3, 0), segments: live(30, 0.5, 0), outage: live(2, 0.5, 15) };
// 2b. Seek back, pause, catch up, go live.
{
  const p = new RC.Playback({ live: true, speed: 1 });
  p.clock.note(98, 98, 96); p.clock.note(100, 100); p.start(100, null, 100); p.playing = true;
  const at0 = p.time;
  p.seek(60); p.update(110); p.clock.note(110, 110); p.advance(1, 111);
  const behind = p.time, wasFollowing = p.following;
  p.speed = 100; p.advance(1, 112);
  const caught = p.following;
  p.seek(10); p.goLive(112);
  const q = new RC.Playback({ live: true, speed: 1 });      // the page slept for ten minutes: it jumps, it does not race
  q.clock.note(100, 100, 98); q.start(100, null, 100); q.playing = true; q.clock.cut(); q.clock.note(700, 700, 698); q.update(700); q.advance(0.016, 700);
  out.moves = { at0, behind, wasFollowing, caught, live: p.time, slept: q.time };
}
// 2c. The store: the same game in parts and as one replay gives the same picture; games never move on the timeline.
{
  const W = 80, H = 60, rows = []; for (let y = 0; y < H; y++) { let r = ""; for (let x = 0; x < W; x++) r += y > 10 && y < 50 && x > 3 && x < 76 && !(x === 40 && y < 30) ? "0" : "1"; rows.push(r); }
  const ox = 5000, oy = 4000, all = [];
  for (let i = 0; i < 60; i++) all.push({ a: 0, t: i / 2, x: 8 + i, y: 35, hp: 1, mhp: 1, mp: 0, mmp: 0, xp: 0, lvl: 1, mon: [[1, "Fallen", 9 + i, 35, 5, 9]] });
  const ev = [{ t: 3, a: 0, k: "kill", type: "Fallen", xp: 4, x: 20, y: 35 }, { t: 21, a: 0, k: "kill", type: "Zombie", xp: 9, x: 50, y: 35 }];
  const marks = [{ x: 8, y: 35, k: "spawn", label: "Spawn" }, { x: 60, y: 35, k: "exit", label: "Warp 0" }];
  const whole = { v: 2, areas: [{ id: 2, area: "Moor", origin: [ox, oy], w: W, h: H, rows, marks }], frames: all, events: ev };
  const abs = (f) => Object.assign({}, f, { x: f.x + ox, y: f.y + oy }, f.mon ? { mon: f.mon.map((m) => [m[0], m[1], m[2] + ox, m[3] + oy, m[4], m[5]]) } : {});
  const part = (from, to, free) => ({ v: 2, tail: 1, areas: [{ id: 2, area: "Moor", origin: [0, 0], free, marks: from ? [{ x: ox + 61, y: oy + 35, k: "exit", label: "To Den" }] : [] }],
    frames: all.filter((f) => f.t >= from && f.t < to).map(abs), events: ev.filter((e) => e.t >= from && e.t < to).map(abs) });
  const runs = (x0, x1) => { const o = []; for (let y = 0; y < H; y++) { let n = 0; for (let x = x0; x <= x1; x++) { if (x < x1 && rows[y][x] === "0") n++; else { if (n) o.push(oy + y, ox + x - n, n); n = 0; } } } return o; };
  const draw = (m, dx) => { const s = []; for (let y = 0; y < m.h; y++) for (let x = 0; x < m.w; x++) if (m.disc[y * m.w + x] < Infinity) s.push([x + m.gx, y + m.gy, m.disc[y * m.w + x]].join()); const w = []; for (let i = 0; i < m.nwalls; i += 5) w.push([m.walls[i] + dx[0], m.walls[i + 1] + dx[1], m.walls[i + 2] + dx[0], m.walls[i + 3] + dx[1], m.walls[i + 4]].join()); return s.sort().join(";") + "#" + w.sort().join(";"); };
  const ref = draw(RC.buildArea(whole.areas[0], all), [ox, oy]);
  const a = new RC.LiveStore(); a.setGames([{ episode: 7, title: "Game 7", state: "completed", duration: 50, src: "x" }, { episode: 8, title: "Game 8", state: "running", duration: 0 }]);
  const how = [a.add(8, part(0, 10, runs(0, 45))), a.add(8, part(10, 20, runs(45, 70))), a.add(8, part(20, 40, runs(70, W)))];
  const b = new RC.LiveStore(); b.setGames([{ episode: 7, title: "Game 7", state: "completed", duration: 50, src: "x" }, { episode: 8, title: "Game 8", state: "running", duration: 10, src: "y" }]);
  b.add(8, part(20, 40, runs(40, W)));           // the page opens in the middle of the game
  const base = b.game(8).base, t = b.frames[0].t;
  const late = b.add(8, whole), again = b.add(8, whole);   // then the stored part of the game arrives, twice
  const older = b.add(7, whole);
  out.store = { how, sameLive: draw(a.areas[0].map, [0, 0]) === ref, sameLate: draw(b.areas[0].map, [0, 0]) === ref, late, again, older, base, base7: b.game(7).base,
    fixed: b.frames.find((f) => f.lt === 20 && f.t >= base).t === t, frames: [a.frames.length, b.frames.length], events: [a.events.length, b.events.length],
    sorted: b.frames.every((f, i) => !i || f.t > b.frames[i - 1].t), marks: b.areas[0].marks.map((m) => m.label), begin: b.begin(), end: b.end(), chapters: b.chapters().map((c) => c.episode) };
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
// 5b. A known area (a town) is drawn whole from its first frame, recorded or live, also when told after some frames.
{
  const rows = []; for (let y = 0; y < 60; y++) rows.push(y >= 25 && y < 28 ? "0".repeat(60) : "1".repeat(60));
  const m = RC.buildArea({ w: 60, h: 60, rows, known: 1 }, [{ t: 4, x: 5, y: 26 }, { t: 10, x: 8, y: 26 }]);
  const st = new RC.LiveStore(); st.setGames([{ episode: 1, title: "g", state: "running", duration: 0 }]);
  const area = (known) => ({ id: 1, area: "Rogue Encampment", origin: [0, 0], free: [126, 100, 60], known, marks: known ? [{ x: 130, y: 126, k: "npc", label: "Akara" }] : [{ x: 130, y: 126, k: "spawn", label: "Spawn" }] });
  const frame = (t) => ({ a: 0, t, x: 105, y: 126, hp: 1, mhp: 1, mp: 0, mmp: 0, xp: 0, lvl: 1, mon: [] });
  st.add(1, { v: 2, tail: 1, areas: [area(0)], frames: [frame(1)] });
  const lm = st.areas[0].map, seen = () => { let n = 0; for (const d of lm.disc) if (d < Infinity) n++; return n; };
  const before = seen();
  st.add(1, { v: 2, tail: 1, areas: [area(1)], frames: [frame(2)] });
  out.known = { far: m.disc[26 * 60 + 59], before, after: seen(), marks: st.areas[0].marks.map((x) => x.label), kind: RC.markInfo({ k: "npc", label: "Akara" }).kind,
    acts: [1, 40, 75, 103, 109, 1075, undefined].map(RC.actOf) };
}
// 6. Wording: nothing internal reaches the page.
{
  out.words = {
    warp: RC.markInfo({ k: "exit", label: "Warp 0", x: 1, y: 1 }),
    to: RC.markInfo({ k: "exit", label: "To Blood Moor" }),
    spawn: RC.markInfo({ k: "spawn", label: "Spawn" }),
    kill: RC.describe({ k: "kill", type: "Zombie", xp: 33 }).text,
    loot: RC.describe({ k: "loot", item: "Boots", q: 7 }).text,
    finds: [[7, "Boots"], [6, "Doom Band"], [2, "Ber Rune"], [4, "Cap of the Fox"], [2, "Cap"]].map(([q, item]) => { const d = RC.describe({ k: "loot", q, item }); return [d.tone, d.key]; }),
    exit: RC.describe({ k: "exit", name: "stop command" }).text,
    done: RC.describe({ k: "done", name: "Run over (countess.js, mlvl 7)" }).text,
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

    def test_live_plays_at_normal_speed_without_stops(self):
        """Regression: with parts of 30 s the page ran at 10x for a few seconds, then stood still until the next part."""
        for name, lag in (("smooth", 9.5), ("jitter", 11), ("segments", 38)):
            r = self.out["live"][name]
            self.assertLessEqual(r["maxRate"], 1.16, name)
            self.assertGreaterEqual(r["minRate"], 0.89, name)
            self.assertLess(r["still"], 0.1 if name != "jitter" else 1.5, name)      # jitter: may pause once while it learns
            self.assertLess(r["lag"], lag, name)
            self.assertEqual((r["back"], r["following"]), (0, True), name)

    def test_live_recovers_from_a_network_hole(self):
        r = self.out["live"]["outage"]
        self.assertLess(r["still"], 13)                # a hole of 15 s, 8 s of reserve
        self.assertLessEqual(r["maxRate"], 1.16)       # no fast forward afterwards
        self.assertEqual((r["stillLate"], r["back"]), (0, 0))

    def test_moving_around_in_a_live_game(self):
        m = self.out["moves"]
        self.assertEqual(m["at0"], 92)                 # 8 s behind the data
        self.assertEqual((m["behind"], m["wasFollowing"]), (61, False))     # someone who scrubbed back is not dragged to the end
        self.assertTrue(m["caught"])                   # reached the game again: follows it
        self.assertGreater(m["live"], 95)
        self.assertGreater(m["slept"], 690)

    def test_live_store(self):
        r = self.out["store"]
        self.assertEqual(r["how"], ["append"] * 3)
        self.assertTrue(r["sameLive"])                 # map built bit by bit = map built at once
        self.assertTrue(r["sameLate"])
        self.assertEqual((r["late"], r["again"], r["older"]), ("rebuild", "", "rebuild"))
        self.assertTrue(r["fixed"] and r["sorted"])
        self.assertEqual((r["frames"], r["events"]), ([60, 120], [2, 4]))
        self.assertEqual(r["marks"], ["To Den", "Spawn"])       # "Warp 0" gave way to where it leads
        self.assertEqual((r["base"], r["base7"], r["begin"], r["chapters"]), (0, -51, -51, [7, 8]))
        self.assertEqual(r["end"], 29.5)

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

    def test_a_known_area_is_drawn_whole(self):
        k = self.out["known"]
        self.assertEqual(k["far"], 4)            # from the first frame, out of any sight radius
        self.assertLess(k["before"], 60)
        self.assertEqual(k["after"], 60)
        self.assertEqual(k["marks"], ["Akara"])  # the person wins over the arrival mark at her side
        self.assertEqual(k["kind"], "npc")
        self.assertEqual(k["acts"], [1, 2, 3, 4, 5, 3, 0])   # two acts are never drawn on top of each other

    def test_player_wording(self):
        w = self.out["words"]
        self.assertEqual(w["warp"]["label"], "Passage")
        self.assertEqual((w["to"]["kind"], w["to"]["label"]), ("exit", "To Blood Moor"))
        self.assertEqual(w["spawn"]["label"], "Start")
        self.assertEqual(w["kill"], "Killed Zombie (+33 xp)")
        self.assertEqual(w["loot"], "Picked up Boots (unique)")
        # rares, sets, uniques and runes are key moments in their own color; magic and plain items are not
        self.assertEqual(w["finds"], [["unique", True], ["rare", True], ["rune", True], ["minor", False], ["minor", False]])
        self.assertEqual(w["title"], "Hero game 4")
        self.assertEqual(w["exit"], "You stopped the game")
        self.assertEqual(w["done"], "Run over")
        for text in json.dumps(self.out).lower().split():
            self.assertNotIn(".js", text)
            self.assertNotIn("mlvl", text)

    def test_terrain_wash(self):
        grass, town, other = self.out["palette"]
        self.assertNotEqual(grass, town)
        self.assertNotEqual(other, grass)


if __name__ == "__main__":
    unittest.main()
