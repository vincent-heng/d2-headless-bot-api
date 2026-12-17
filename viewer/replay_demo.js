"use strict";
// Synthetic demo replay: proves the viewer, not the game.
function seededRandom(seed) {  // mulberry32
  return () => {
    seed |= 0;
    seed = (seed + 0x6d2b79f5) | 0;
    let t = Math.imul(seed ^ (seed >>> 15), 1 | seed);
    t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

function demoReplay() {
  const random = seededRandom(12345);
  const W = 96, H = 56;
  const grid = [...Array(H)].map(() => Array(W).fill(1));
  const rooms = [[6, 6, 14, 10], [34, 8, 16, 12], [64, 6, 18, 14], [62, 34, 20, 14], [30, 34, 16, 12], [6, 36, 14, 12]];
  const carve = (x, y, w, h) => {
    for (let j = y; j < y + h; j++) for (let i = x; i < x + w; i++) if (grid[j] && grid[j][i] !== undefined) grid[j][i] = 0;
  };
  const centre = (r) => [Math.floor(r[0] + r[2] / 2), Math.floor(r[1] + r[3] / 2)];
  rooms.forEach((r) => carve(...r));
  for (let i = 1; i < rooms.length; i++) {  // L-shaped corridors between consecutive rooms
    const a = centre(rooms[i - 1]), b = centre(rooms[i]);
    for (let x = Math.min(a[0], b[0]); x <= Math.max(a[0], b[0]); x++) carve(x, a[1] - 1, 1, 3);
    for (let y = Math.min(a[1], b[1]); y <= Math.max(a[1], b[1]); y++) carve(b[0] - 1, y, 3, 1);
  }
  const monsters = [];
  let id = 0;
  rooms.slice(1).forEach((r) => {
    for (let k = 0; k < 4; k++) {
      const hp = 20 + Math.floor(random() * 30);
      monsters.push({
        id: ++id, type: ["Fallen", "Zombie", "Rogue"][Math.floor(random() * 3)],
        x: r[0] + 2 + random() * (r[2] - 4), y: r[1] + 2 + random() * (r[3] - 4),
        hp, mhp: hp, xp: 12 + Math.floor(random() * 8), alive: true,
      });
    }
  });
  const p = { x: centre(rooms[0])[0], y: centre(rooms[0])[1], hp: 55, mhp: 55, mp: 20, mmp: 20, xp: 0, lvl: 1 };
  const path = rooms.map(centre), out = [], outFrames = [], levelXp = [0, 40, 100, 190, 300, 450];
  let waypoint = 1, t = 0, cooldown = 0;
  const say = (k, o) => out.push({ t: +t.toFixed(1), k, ...o });
  say("area", { name: "Demo area" });
  for (let n = 0; n < 4000 && waypoint < path.length; n++, t += 0.1) {
    const alive = monsters.filter((m) => m.alive);
    alive.forEach((m) => {  // monsters close in and hit
      const d = Math.hypot(m.x - p.x, m.y - p.y);
      if (d < 9 && d > 1.5) { m.x += ((p.x - m.x) / d) * 0.3; m.y += ((p.y - m.y) / d) * 0.3; }
      else if (d <= 1.5 && random() < 0.05) p.hp -= 3 + Math.floor(random() * 4);
    });
    let target = null, targetDist = 8;
    alive.forEach((m) => { const d = Math.hypot(m.x - p.x, m.y - p.y); if (d < targetDist) { targetDist = d; target = m; } });
    if (target) {
      if (targetDist > 1.6) { p.x += ((target.x - p.x) / targetDist) * 0.6; p.y += ((target.y - p.y) / targetDist) * 0.6; }
      else if (--cooldown <= 0) {
        cooldown = 6;
        target.hp -= 14;
        if (target.hp <= 0) {
          target.alive = false;
          p.xp += target.xp;
          say("kill", { type: target.type, xp: target.xp, x: +target.x.toFixed(1), y: +target.y.toFixed(1) });
          while (p.lvl < levelXp.length && p.xp >= levelXp[p.lvl]) { p.lvl++; p.mhp += 14; p.hp = p.mhp; say("level", { lvl: p.lvl }); }
        }
      }
    } else {
      const w = path[waypoint], d = Math.hypot(w[0] - p.x, w[1] - p.y);
      if (d < 1.2) waypoint++;
      else { p.x += ((w[0] - p.x) / d) * 0.6; p.y += ((w[1] - p.y) / d) * 0.6; }
    }
    if (p.hp < p.mhp * 0.4) { p.hp = Math.min(p.mhp, p.hp + 30); say("potion", { kind: "hp" }); }
    if (n % 5 === 0) {
      outFrames.push({
        t: +t.toFixed(1), x: +p.x.toFixed(2), y: +p.y.toFixed(2), hp: Math.floor(p.hp), mhp: p.mhp, mp: p.mp, mmp: p.mmp, xp: p.xp, lvl: p.lvl,
        mon: alive.filter((m) => Math.hypot(m.x - p.x, m.y - p.y) < 18).map((m) => [m.id, m.type, +m.x.toFixed(1), +m.y.toFixed(1), m.hp, m.mhp]),
      });
    }
  }
  say("done", { name: "Demo run complete" });
  const first = centre(rooms[0]), last = centre(rooms[rooms.length - 1]);
  return {
    v: 1, meta: { title: "Synthetic demo run" },
    map: {
      area: "Demo area", w: W, h: H, rows: grid.map((r) => r.join("")),
      marks: [{ x: first[0], y: first[1], k: "exit", label: "Start" }, { x: last[0], y: last[1], k: "exit", label: "Next area" }],
    },
    frames: outFrames, events: out,
  };
}
