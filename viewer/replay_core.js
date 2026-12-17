"use strict";
// Replay viewer core: playback clock, live refresh, map discovery and wording. No DOM here, so node can test it
// (tests/test_viewer_core.py). The page itself is viewer.js.
(function (root, factory) {
  if (typeof module === "object" && module.exports) module.exports = factory();
  else root.ReplayCore = factory();
})(typeof self !== "undefined" ? self : this, function () {
  const TAIL = 1.5;   // seconds from the end of the data that count as "at the live edge"

  function formatClock(s) {
    s = Math.max(0, Math.floor(s));
    const h = Math.floor(s / 3600), m = Math.floor((s % 3600) / 60), sec = s % 60;
    const two = (n) => String(n).padStart(2, "0");
    return h ? `${h}:${two(m)}:${two(sec)}` : `${m}:${two(sec)}`;
  }

  // The two frames around time t and the interpolation factor between them.
  function framesAt(frames, t) {
    let lo = 0, hi = frames.length - 1;
    while (lo < hi) {
      const mid = (lo + hi + 1) >> 1;
      if (frames[mid].t <= t) lo = mid; else hi = mid - 1;
    }
    const a = frames[lo], b = frames[Math.min(lo + 1, frames.length - 1)];
    return { a, b, index: lo, k: b.t > a.t ? Math.min(1, Math.max(0, (t - a.t) / (b.t - a.t))) : 0 };
  }

  // ---- playback clock ------------------------------------------------------------------------------
  // The clock only ever moves by advance() and seek(). A data refresh (update) changes the length, never the position:
  // the position is read when the new data ARRIVES, not when the request left. Reading it at request time rewound
  // playback by (speed x fetch time) at every live refresh.
  class Playback {
    constructor(opts) {
      opts = opts || {};
      this.time = 0;
      this.duration = 1;
      this.playing = false;
      this.speed = opts.speed || 1;
      this.live = !!opts.live;
      this.loaded = false;
      this.following = false;     // live page that tracks the newest data (until the user seeks away)
    }
    // First data. A live page opens at the edge, a recorded one at the start (or at `at`).
    start(duration, at) {
      this.duration = Math.max(1, duration);
      this.time = at != null ? Math.min(at, this.duration) : (this.live ? this.duration : 0);
      this.loaded = true;
      this.following = this.live && at == null;
    }
    // Fresh data of the same replay. The position is kept, clamped to the new length. `moved` is the new position of the
    // place under the playhead when the timeline itself shifted (the window of games slid: see anchorTime), else null.
    update(duration, moved) {
      this.duration = Math.max(1, duration);
      this.time = Math.min(Math.max(0, moved != null ? moved : this.time), this.duration);
    }
    // Plays `dt` seconds of wall time. A following live page runs faster than the selected speed when it is behind the
    // data (new data comes in chunks of several seconds): it closes the gap in about 3 s, without ever jumping.
    advance(dt) {
      if (!this.playing) return;
      const rate = this.following ? Math.max(this.speed, (this.duration - this.time) / 3) : this.speed;
      this.time = Math.min(this.duration, this.time + dt * rate);
      if (this.time >= this.duration && !this.live) this.playing = false;
    }
    seek(t) { this.time = Math.min(this.duration, Math.max(0, t)); this.following = false; }
    goLive() { this.time = Math.min(this.time, this.duration); this.following = this.live; this.playing = true; }
    atEdge() { return this.time >= this.duration - TAIL; }
  }

  // The chapter under time t and the position inside it, to find the same place again after the timeline changed.
  function anchorAt(chapters, t) {
    let c = null;
    for (const m of chapters || []) if (m.t <= t) c = m;
    return c && c.episode != null ? { episode: c.episode, offset: t - c.t } : null;
  }
  // Where that place is on a newer version of the timeline, or null when it is unknown or gone.
  function anchorTime(anchor, chapters) {
    if (!anchor) return null;
    const c = (chapters || []).find((m) => m.episode === anchor.episode);
    return c ? c.t + anchor.offset : null;
  }
  function chapterAt(chapters, t) {
    let c = null;
    for (const m of chapters || []) if (m.t <= t) c = m;
    return c;
  }

  // ---- map discovery -------------------------------------------------------------------------------
  const REVEAL = 14;   // cells around the player that get drawn
  const OFFSETS = (() => {
    const o = [];
    for (let dy = -REVEAL; dy <= REVEAL; dy++) for (let dx = -REVEAL; dx <= REVEAL; dx++) if (dx * dx + dy * dy <= REVEAL * REVEAL + 8) o.push([dx, dy]);
    return o;
  })();

  // For one area: the time each walkable cell was first within sight of the player, and the wall edges between a
  // discovered floor cell and a blocked one. Frames: those of this area, in time order.
  function buildArea(area, frames) {
    const w = area.w, h = area.h, rows = area.rows;
    const walk = new Uint8Array(w * h);
    for (let y = 0; y < h; y++) { const r = rows[y] || ""; for (let x = 0; x < w; x++) if (r.charCodeAt(x) === 48) walk[y * w + x] = 1; }
    const disc = new Float32Array(w * h).fill(Infinity);
    let lx = -99, ly = -99;
    for (const f of frames) {
      const cx = Math.floor(f.x), cy = Math.floor(f.y);
      if (Math.abs(cx - lx) < 3 && Math.abs(cy - ly) < 3) continue;
      lx = cx; ly = cy;
      for (const [dx, dy] of OFFSETS) {
        const x = cx + dx, y = cy + dy;
        if (x < 0 || y < 0 || x >= w || y >= h) continue;
        const i = y * w + x;
        if (walk[i] && disc[i] === Infinity) disc[i] = f.t;
      }
    }
    const seg = [];     // x1, y1, x2, y2, t
    const open = (x, y) => x >= 0 && y >= 0 && x < w && y < h && walk[y * w + x] === 1;
    for (let y = 0; y < h; y++) {
      for (let x = 0; x < w; x++) {
        const i = y * w + x, t = disc[i];
        if (t === Infinity) continue;
        if (!open(x + 1, y)) seg.push(x + 1, y, x + 1, y + 1, t);
        if (!open(x - 1, y)) seg.push(x, y, x, y + 1, t);
        if (!open(x, y + 1)) seg.push(x, y + 1, x + 1, y + 1, t);
        if (!open(x, y - 1)) seg.push(x, y, x + 1, y, t);
      }
    }
    return { w, h, disc, walls: Float32Array.from(seg), ox: area.origin ? area.origin[0] : 0, oy: area.origin ? area.origin[1] : 0 };
  }

  // ---- wording: what a player reads ------------------------------------------------------------------
  const QUALITY = { 1: "low quality", 2: "", 3: "superior", 4: "magic", 5: "set", 6: "rare", 7: "unique", 8: "crafted" };
  // Titles and names come from the recorder and the game tables; "Warp 0" and "episode 4" are the recorder's words.
  function cleanName(t) {
    return String(t == null ? "" : t).replace(/\bepisode (\d+)/gi, (m, n) => "game " + n).replace(/^Warp \d+$/, "Passage");
  }
  const clean = (t) => cleanName(t);
  // The brain's reasons for ending a game, in words for the player (same wording as the game page).
  const REASONS = [
    [/\bstop command\b/g, "you stopped the game"], [/\bwatchdog: no progress\b/g, "no progress for too long"],
    [/\bbags full with nothing to sell\b/g, "bags full, nothing left to sell"], [/\bmission: hop took too long\b/g, "a level change took too long"],
    [/\bmission: the NPC did not move the quest on\b/g, "the quest giver did not respond"], [/\bmission: /g, ""], [/\bepisodes done\b/g, "all games played"],
  ];
  const INTERNAL = /\.js\b|\.cpp\b|\.txt\b|SoloIndex|SoloPlay|kolbot|mlvl|GRIND_ZONES|charlvl|Check\.|me\.diff|goldScripts/i;
  function reasonText(t) {
    let out = cleanName(t), prev;
    do { prev = out; out = out.replace(/\s*\(([^()]*)\)/g, (m, inner) => (INTERNAL.test(inner) ? "" : m)); } while (out !== prev);
    out = out.split("; ").filter((p) => !INTERNAL.test(p)).join("; ");
    for (const [re, to] of REASONS) out = out.replace(re, to);
    return out.charAt(0).toUpperCase() + out.slice(1);
  }

  // One journal line: icon name, text, tone, and whether it is a key moment (shown under the "Key moments" filter).
  function describe(e) {
    switch (e.k) {
      case "kill": return { icon: "skull", text: `Killed ${clean(e.type)}${e.xp ? ` (+${e.xp} xp)` : ""}`, tone: "minor", key: false, group: "kill" };
      case "level": return { icon: "star", text: `Reached level ${e.lvl}`, tone: "level", key: true, group: "key" };
      case "area": return { icon: "map-pin", text: `Entered ${clean(e.name)}`, tone: "", key: true, group: "key" };
      case "leave": return { icon: "log-out", text: `Left ${clean(e.name)}`, tone: "minor", key: false, group: "other" };
      case "exit": return { icon: "log-out", text: reasonText(e.name) || "Left the game", tone: "", key: true, group: "key" };
      case "join": return { icon: "door-open", text: reasonText(e.name) || "Joined a game", tone: "", key: true, group: "key" };
      case "done": return { icon: "check", text: reasonText(e.name) || "Game over", tone: "done", key: true, group: "key" };
      case "potion": return { icon: "dot", text: `Drank a ${e.kind === "mp" ? "mana" : "health"} potion`, tone: "minor", key: false, group: "other" };
      case "chicken": return { icon: "triangle-alert", text: "Left the game at low life", tone: "warn", key: true, group: "key" };
      case "died": return { icon: "skull", text: "Died", tone: "died", key: true, group: "key" };
      case "gold": return { icon: "coins", text: `Picked up ${e.amount} gold`, tone: "minor", key: false, group: "loot" };
      case "loot": {
        const q = QUALITY[e.q] || "", good = e.q >= 4 && e.q <= 8;
        const text = e.item === "Item" ? `Picked up ${q ? q + " " : ""}item` : `Picked up ${clean(e.item)}${good ? ` (${q})` : ""}`;
        return { icon: "gem", text, tone: e.q >= 5 && e.q <= 8 ? "level" : "minor", key: good, group: "loot" };
      }
      default: return { icon: "dot", text: String(e.k || ""), tone: "minor", key: false, group: "other" };
    }
  }

  // What a map mark means to the player. Returns {kind: "exit"|"spawn"|"waypoint"|"stairs", label}.
  function markInfo(m) {
    const label = cleanName(m.label || "");
    if (/waypoint/i.test(label)) return { kind: "waypoint", label };
    if (/stair|ladder|descend|ascend/i.test(label)) return { kind: "stairs", label };
    if (m.k === "exit") return { kind: "exit", label };
    return { kind: "spawn", label: label === "Spawn" ? "Start" : label };
  }

  // Map wash by terrain: a tint the viewer multiplies onto the paper. The area name is the only hint the replay holds, so
  // this is a keyword guess with a plain default.
  const WASH = { town: "#f4e4b8", grass: "#cddbae", stone: "#cfd0cc", desert: "#f3d3a0", jungle: "#bcd6a2", snow: "#d8e6f0", hell: "#e8bba8" };
  const RULES = [
    [/encampment|harrogath|lut gholein|kurast docks|pandemonium fortress|\btown\b/i, "town"],
    [/arreat|glacial|frigid|frozen|\bice\b|crystalline|nihlathak|worldstone|bloody foothills/i, "snow"],
    [/plains of despair|river of flame|chaos|city of the damned|\bhell\b|forge|outer steppes/i, "hell"],
    [/rocky waste|dry hills|far oasis|lost city|valley of snakes|canyon|halls of the dead|ancient tunnels|stony tomb|desert/i, "desert"],
    [/spider|flayer|kurast|travincal|jungle|swamp|marsh|dark wood|moor|plains|field|tamoe|highland|forest|wilderness/i, "grass"],
  ];
  // Three close shades of the wash, picked per cell so the floor reads as hand-painted, not flat.
  function paletteFor(name) {
    let base = WASH.stone;
    for (const [re, key] of RULES) if (re.test(name || "")) { base = WASH[key]; break; }
    const n = parseInt(base.slice(1), 16), c = [n >> 16 & 255, n >> 8 & 255, n & 255];
    return [1, 0.97, 0.94].map((f) => "#" + c.map((v) => Math.round(v * f).toString(16).padStart(2, "0")).join(""));
  }

  // The title shown on the page: the recorder's raw title minus anything that is not for players.
  function pageTitle(meta) {
    const t = cleanName((meta && meta.title) || "").trim();
    return t || "Replay";
  }

  return { reasonText, TAIL, formatClock, framesAt, Playback, anchorAt, anchorTime, chapterAt, buildArea, describe, markInfo, paletteFor, pageTitle, cleanName, REVEAL };
});
