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

  // ---- live clock ----------------------------------------------------------------------------------
  // Where a live page should be, in the manner of a video player: a few seconds behind the newest data, moving at normal
  // speed. Data comes in parts; a part that ends at game time `edge` and lands at wall time `at` says two things: the best
  // case line (edge - at), and how long the page had to live on the part before it (at - previous edge). The delay is the
  // smallest one that would have left no hole over the last minute, plus a margin. So it settles by itself: 8 s with a part
  // every 2 s, half a minute if a server only has parts of 30 s, more for a while after a network hiccup.
  class LiveClock {
    constructor(opts) {
      opts = opts || {};
      this.min = opts.min || 8; this.max = opts.max || 60; this.margin = opts.margin || 1.5; this.window = opts.window || 60;
      this.notes = []; this.edge = null; this.kept = 0; this.keptUntil = -Infinity;
    }
    // A part landed: it runs from game time `start` to `edge`.
    note(edge, at, start) {
      if (this.edge != null && edge <= this.edge) return;
      const from = this.edge != null ? this.edge : start != null ? start : edge;
      this.notes.push({ at, lead: edge - at, need: at - from });
      this.edge = edge;
      while (this.notes.length > 4 && at - this.notes[0].at > this.window) this.notes.shift();
    }
    // A new game starts, its time does not continue the old one; or the page slept. The delay learned so far holds for a while.
    cut() {
      const n = this.notes.length;
      if (n) { this.kept = this.delay(); this.keptUntil = this.notes[n - 1].at + this.window; }
      this.notes = []; this.edge = null;
    }
    lead() { let v = -Infinity; for (const n of this.notes) v = Math.max(v, n.lead); return v; }
    delay() {
      const count = this.notes.length;
      if (!count) return Math.max(this.min, this.kept);
      let need = -Infinity;
      for (const n of this.notes) need = Math.max(need, n.need);
      const kept = this.notes[count - 1].at < this.keptUntil ? this.kept : 0;
      return Math.min(this.max, Math.max(this.min, kept, this.lead() + need + this.margin));
    }
    target(now) { return this.notes.length ? now + this.lead() - this.delay() : null; }
  }

  // ---- playback clock ------------------------------------------------------------------------------
  // The clock only ever moves by advance(), seek() and goLive(). A data refresh (update) changes the length, never the
  // position: the position is read when the new data ARRIVES, not when the request left. Reading it at request time rewound
  // playback by (speed x fetch time) at every live refresh.
  //
  // A live page that follows the game plays at normal speed, whatever speed is selected, a few seconds behind the data
  // (LiveClock). It used to run at up to (gap / 3) times normal speed to reach the newest data, then stood still until the
  // next part: with parts of 30 s that was 10 s of fast forward and 20 s of still image, over and over.
  const JUMP = 30;          // seconds behind the live position from which the page jumps instead of catching up
  class Playback {
    constructor(opts) {
      opts = opts || {};
      this.time = 0;
      this.begin = 0;           // the timeline can start before 0: a live page puts the older games there
      this.duration = 1;        // end of the timeline
      this.playing = false;
      this.speed = opts.speed || 1;
      this.live = !!opts.live;
      this.clock = opts.clock || new LiveClock();
      this.loaded = false;
      this.following = false;   // live page that tracks the game (until the user seeks away)
      this.holding = false;     // following, but there is nothing to play yet
    }
    // First data. A live page opens at the live position, a recorded one at the start (or at `at`).
    start(duration, at, now) {
      this.duration = Math.max(this.begin + 1, duration);
      this.loaded = true;
      this.following = this.live && at == null;
      if (at != null) this.time = Math.min(at, this.duration);
      else if (this.live) this.sync(now);
      else this.time = this.begin;
    }
    clamp(t) { return Math.min(this.duration, Math.max(this.begin, t)); }
    livePos(now) { const t = now == null ? null : this.clock.target(now); return t == null ? this.duration : this.clamp(t); }
    // Goes to the live position at once: page opened, Live button, page visible again.
    sync(now) { this.time = this.livePos(now); this.holding = false; }
    // Fresh data of the same replay. The position is kept, clamped to the new length. `moved` is the new position of the
    // place under the playhead when the timeline itself shifted (the window of games slid: see anchorTime), else null.
    update(duration, moved) {
      this.duration = Math.max(this.begin + 1, duration);
      this.time = this.clamp(moved != null ? moved : this.time);
    }
    // Plays `dt` seconds of wall time; `now` is the wall clock the live clock was fed with.
    advance(dt, now) {
      if (!this.playing) return;
      if (this.following) {
        const target = now == null ? null : this.clock.target(now);
        if (target != null && target - this.time > JUMP && this.duration - this.time > JUMP) { this.sync(now); return; }
        if (this.holding) {     // wait until the reserve is back: starting again with an empty one would stutter
          if (this.time >= this.duration || (target != null && target < this.time)) return;
          this.holding = false;
        }
        const rate = target == null ? 1 : 1 + Math.max(-0.1, Math.min(0.15, (target - this.time) * 0.05));   // too small to be seen
        this.time += dt * rate;
        if (this.time >= this.duration) { this.time = this.duration; this.holding = true; }
        return;
      }
      this.time = Math.min(this.duration, this.time + dt * this.speed);
      if (!this.live) { if (this.time >= this.duration) this.playing = false; }
      else if (this.time >= this.livePos(now)) { this.following = true; this.holding = this.time >= this.duration; }   // caught up with the game
    }
    seek(t) { this.time = this.clamp(t); this.following = this.holding = false; }
    goLive(now) { this.following = this.live; this.playing = true; this.sync(now); }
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
  const PLACES = { npc: 1, stash: 1, waypoint: 1 };   // fixed places of a level: they win over an arrival mark at their side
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
    if (area.known && frames.length) for (let i = 0; i < w * h; i++) if (walk[i]) disc[i] = frames[0].t;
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
    const ox = area.origin ? area.origin[0] : 0, oy = area.origin ? area.origin[1] : 0;
    // ox, oy: added to every position of the area; gx, gy: engine position of grid cell (0, 0); base: added to every time.
    return { w, h, disc, walls: Float32Array.from(seg), nwalls: seg.length, ox, oy, gx: ox, gy: oy, base: 0 };
  }

  // The same map, built bit by bit for a game being played: cells and positions are engine coordinates, times are those of
  // the game. buildArea reads the whole area again; doing that at every part of a live game made the page stutter.
  class LiveMap {
    constructor() {
      this.w = this.h = 0; this.gx = this.gy = 0; this.ox = this.oy = 0; this.base = 0;
      this.walk = new Uint8Array(0); this.disc = new Float32Array(0);
      this.walls = new Float32Array(1024); this.nwalls = 0;
      this.lx = this.ly = -1e9; this.first = Infinity; this.stale = false;
      this.known = false; this.shown = false;   // known: the whole layout is drawn from the first frame (a town)
    }
    _showAll(t) {
      this.shown = true;
      const w = this.w;
      for (let y = 0; y < this.h; y++) for (let x = 0; x < w; x++) this._show(y * w + x, x + this.gx, y + this.gy, t);
    }
    _show(i, x, y, t) {      // uncovers a floor cell and the walls around it
      const walk = this.walk, w = this.w;
      if (!walk[i] || this.disc[i] !== Infinity) return;
      this.disc[i] = t;
      if (!walk[i + 1]) this._wall(x + 1, y, x + 1, y + 1, t);
      if (!walk[i - 1]) this._wall(x, y, x, y + 1, t);
      if (!walk[i + w]) this._wall(x, y + 1, x + 1, y + 1, t);
      if (!walk[i - w]) this._wall(x, y, x + 1, y, t);
    }
    _fit(x0, y0, x1, y1) {      // grows the grid so that it holds the box, with room to spare
      if (this.w && x0 >= this.gx && y0 >= this.gy && x1 < this.gx + this.w && y1 < this.gy + this.h) return;
      const pad = 64, has = this.w > 0;
      const nx = Math.min(has ? this.gx : Infinity, x0 - pad), ny = Math.min(has ? this.gy : Infinity, y0 - pad);
      const w = Math.max(has ? this.gx + this.w : -Infinity, x1 + 1 + pad) - nx, h = Math.max(has ? this.gy + this.h : -Infinity, y1 + 1 + pad) - ny;
      const walk = new Uint8Array(w * h), disc = new Float32Array(w * h).fill(Infinity);
      for (let y = 0; y < this.h; y++) {
        const to = (y + this.gy - ny) * w + this.gx - nx;
        walk.set(this.walk.subarray(y * this.w, (y + 1) * this.w), to); disc.set(this.disc.subarray(y * this.w, (y + 1) * this.w), to);
      }
      this.walk = walk; this.disc = disc; this.w = w; this.h = h; this.gx = nx; this.gy = ny;
    }
    _free(i) {
      if (this.walk[i]) return;
      this.walk[i] = 1;
      this.shown = false;
      // Next to floor already drawn: a wall was drawn there, and the cell may have been in sight. Rare; drawn again from the frames.
      if (this.disc[i - 1] < Infinity || this.disc[i + 1] < Infinity || this.disc[i - this.w] < Infinity || this.disc[i + this.w] < Infinity) this.stale = true;
    }
    // Walkable cells as rows of "0" and "1" from an origin, or as runs [y, x, length, ...].
    addRows(ox, oy, rows) {
      const h = rows.length, w = h ? rows[0].length : 0;
      if (!w) return;
      this._fit(ox, oy, ox + w - 1, oy + h - 1);
      for (let y = 0; y < h; y++) {
        const r = rows[y], at = (y + oy - this.gy) * this.w + ox - this.gx;
        for (let x = r.indexOf("0"); x >= 0; x = r.indexOf("0", x + 1)) this._free(at + x);
      }
    }
    addRuns(ox, oy, runs) {
      let x0 = Infinity, y0 = Infinity, x1 = -Infinity, y1 = -Infinity;
      for (let i = 0; i + 2 < runs.length; i += 3) {
        y0 = Math.min(y0, runs[i]); y1 = Math.max(y1, runs[i]); x0 = Math.min(x0, runs[i + 1]); x1 = Math.max(x1, runs[i + 1] + runs[i + 2] - 1);
      }
      if (x0 === Infinity) return;
      this._fit(x0 + ox, y0 + oy, x1 + ox, y1 + oy);
      for (let i = 0; i + 2 < runs.length; i += 3) {
        const at = (runs[i] + oy - this.gy) * this.w + runs[i + 1] + ox - this.gx;
        for (let n = 0; n < runs[i + 2]; n++) this._free(at + n);
      }
    }
    _wall(x1, y1, x2, y2, t) {
      if (this.nwalls + 5 > this.walls.length) { const w = new Float32Array(this.walls.length * 2); w.set(this.walls); this.walls = w; }
      const w = this.walls; let n = this.nwalls;
      w[n++] = x1; w[n++] = y1; w[n++] = x2; w[n++] = y2; w[n++] = t; this.nwalls = n;
    }
    addFrame(f) {
      if (f.lt < this.first) this.first = f.lt;
      if (this.known && !this.shown) this._showAll(this.first);
      const cx = Math.floor(f.x), cy = Math.floor(f.y);
      if (Math.abs(cx - this.lx) < 3 && Math.abs(cy - this.ly) < 3) return;
      this.lx = cx; this.ly = cy;
      this._fit(cx - REVEAL - 1, cy - REVEAL - 1, cx + REVEAL + 1, cy + REVEAL + 1);
      const w = this.w;
      for (const [dx, dy] of OFFSETS) {
        const x = cx + dx, y = cy + dy;
        this._show((y - this.gy) * w + x - this.gx, x, y, f.lt);
      }
    }
    rebuild(frames) {
      this.disc.fill(Infinity); this.nwalls = 0; this.lx = this.ly = -1e9; this.first = Infinity; this.stale = false; this.shown = false;
      for (const f of frames) this.addFrame(f);
    }
  }

  // The act of a level by its id (Levels.txt), 0 when the replay gives none. Each act has its own engine coordinates, so the
  // maps of two acts lie on top of each other and only one may be drawn.
  const actOf = (id) => { const l = id % 1000; return !(l > 0) ? 0 : l < 40 ? 1 : l < 75 ? 2 : l < 103 ? 3 : l < 109 ? 4 : 5; };

  // ---- live store ------------------------------------------------------------------------------------
  // The games of a live page on one timeline. The game being watched when the page opens starts at 0, older games sit before
  // it (negative times) and newer ones after it, so nothing on screen ever moves when a game is added or loaded. Parts (docs/
  // REPLAY_FORMAT.md, "Live tail") and whole replays go through the same add(): what is already there is not added twice.
  const GAP = 1;
  const round2 = (v) => Math.round(v * 100) / 100;
  const eventKey = (e) => [e.lt, e.k, e.name || e.type || e.item || "", e.x || 0, e.y || 0, e.amount || e.lvl || 0].join("|");
  class LiveStore {
    constructor() { this.games = []; this.frames = []; this.events = []; this.areas = []; this.version = 0; }
    game(episode) { return this.games.find((g) => g.episode === episode); }
    // The list of games from the server: [{episode, title, state, duration, src}]. Their length is known before they are loaded.
    setGames(list) {
      for (const m of list) {
        let g = this.game(m.episode);
        if (!g) {
          g = { episode: m.episode, frames: [], events: [], areas: new Map(), end: 0, base: null, loaded: false };
          this.games.push(g); this.games.sort((a, b) => a.episode - b.episode);
        }
        g.title = m.title; g.state = m.state; g.src = m.src; g.stored = m.stored !== false;
        g.end = Math.max(g.end, m.duration || 0);
      }
      this._place();
    }
    // Gives every game its place, next to the ones already placed. A place never changes once given.
    _place() {
      const shown = this.games.filter((g) => g.end > 0 || g.frames.length);
      if (!shown.length) return;
      let i = shown.findIndex((g) => g.base != null);
      if (i < 0) { i = shown.length - 1; shown[i].base = 0; }
      for (let k = i + 1; k < shown.length; k++) if (shown[k].base == null) shown[k].base = round2(shown[k - 1].base + shown[k - 1].end + GAP);
      for (let k = i - 1; k >= 0; k--) if (shown[k].base == null) shown[k].base = round2(shown[k + 1].base - shown[k].end - GAP);
    }
    chapters() { return this.games.filter((g) => g.base != null).map((g) => ({ t: g.base, title: g.title || "Game " + g.episode, state: g.state, episode: g.episode })); }
    begin() { const g = this.games.find((x) => x.base != null); return g ? g.base : 0; }
    end() { let v = 0; for (const g of this.games) if (g.base != null) v = Math.max(v, g.base + g.end); return v; }
    at(t) { let c = null; for (const g of this.games) if (g.base != null && g.base <= t) c = g; return c; }
    _area(g, a) {
      let ar = g.areas.get(a.id);
      if (!ar) {
        ar = { id: a.id, g: g.episode, area: a.area, marks: [], map: new LiveMap(), index: this.areas.length };
        ar.map.palette = paletteFor(a.area);
        g.areas.set(a.id, ar); this.areas.push(ar);
      }
      const o = a.origin || [0, 0];
      if (a.rows) ar.map.addRows(o[0], o[1], a.rows);
      if (a.free) ar.map.addRuns(o[0], o[1], a.free);
      if (a.known && !ar.map.known) { ar.map.known = true; ar.map.stale = true; }   // cells already uncovered are drawn again with the rest
      for (const m of a.marks || []) {
        const x = m.x + o[0], y = m.y + o[1], near = ar.marks.find((n) => Math.abs(n.x - x) < 5 && Math.abs(n.y - y) < 5);
        if (!near) ar.marks.push({ x, y, k: m.k, label: m.label });
        else if (near.k === "spawn" && PLACES[m.k]) { near.label = m.label; near.k = m.k; }
        else if (/^Warp \d+$/.test(near.label) && !/^Warp \d+$/.test(m.label)) { near.label = m.label; near.k = m.k; }   // now we know where it leads
      }
      return ar;
    }
    // Adds a part or a whole replay of one game. Returns "append" when only new things came at the end of the timeline,
    // "rebuild" when something was filled in before, "" when nothing was new.
    add(episode, rep) {
      let g = this.game(episode);
      if (!g) { this.setGames([{ episode, title: "Game " + episode, state: "running", duration: 0 }]); g = this.game(episode); }
      const list = (rep.areas || []).map((a) => [this._area(g, a), a.origin || [0, 0]]);
      const last = g.frames.length ? g.frames[g.frames.length - 1].lt : -1, lastEv = g.events.length ? g.events[g.events.length - 1].lt : -1;
      const fresh = [], old = [], freshEv = [], oldEv = [];
      for (const f of rep.frames || []) {
        const p = list[f.a || 0]; if (!p) continue;
        const [ar, o] = p, n = Object.assign({}, f, { a: ar.index, lt: f.t, x: f.x + o[0], y: f.y + o[1], mon: (f.mon || []).map((m) => [m[0], m[1], m[2] + o[0], m[3] + o[1], m[4], m[5]]) });
        (f.t > last ? fresh : old).push(n);
      }
      const seen = new Set(g.events.map(eventKey));
      for (const e of rep.events || []) {
        const p = list[e.a || 0]; if (!p) continue;
        const [ar, o] = p, n = Object.assign({}, e, { a: ar.index, lt: e.t });
        if (e.x != null && e.y != null) { n.x = round2(e.x + o[0]); n.y = round2(e.y + o[1]); }
        const key = eventKey(n);
        if (seen.has(key)) continue;
        seen.add(key);
        (e.t >= lastEv ? freshEv : oldEv).push(n);
      }
      const have = old.length ? new Set(g.frames.map((f) => f.lt)) : null, missing = old.filter((f) => !have.has(f.lt));
      if (fresh.length) g.end = Math.max(g.end, fresh[fresh.length - 1].lt, 0.01);
      if (g.base == null || (!g.frames.length && fresh.length)) this._place();
      const stamp = (n) => { n.t = round2(n.lt + g.base); return n; };
      const isLast = !this.games.some((x) => x.episode > g.episode && x.frames.length);
      const byT = (a, b) => a.lt - b.lt;
      let how = fresh.length || freshEv.length ? "append" : "";
      if (missing.length || oldEv.length || (how && !isLast)) how = "rebuild";
      if (missing.length) { g.frames = g.frames.concat(missing, fresh).sort(byT); } else for (const f of fresh) g.frames.push(f);
      if (oldEv.length) { g.events = g.events.concat(oldEv, freshEv).sort(byT); } else for (const e of freshEv) g.events.push(e);
      for (const ar of g.areas.values()) { ar.map.base = g.base; if (missing.length) ar.map.stale = true; }
      if (!missing.length) for (const f of fresh) this.areas[f.a].map.addFrame(f);
      for (const ar of g.areas.values()) if (ar.map.stale) ar.map.rebuild(g.frames.filter((f) => f.a === ar.index));
      if (how === "append") {
        for (const f of fresh) this.frames.push(stamp(f));
        for (const e of freshEv) this.events.push(stamp(e));
      } else if (how === "rebuild") {
        this.frames = []; this.events = [];
        for (const f of missing.concat(fresh)) stamp(f);
        for (const e of oldEv.concat(freshEv)) stamp(e);
        for (const x of this.games) { for (const f of x.frames) this.frames.push(f); for (const e of x.events) this.events.push(e); }
      }
      if (how) this.version++;
      return how;
    }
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
  const INTERNAL = /\.js\b|\.cpp\b|\.txt\b|mlvl|GRIND_ZONES|charlvl|Check\.|me\.diff|goldScripts/i;
  function reasonText(t) {
    let out = cleanName(t), prev;
    do { prev = out; out = out.replace(/\s*\(([^()]*)\)/g, (m, inner) => (INTERNAL.test(inner) ? "" : m)); } while (out !== prev);
    out = out.split("; ").filter((p) => !INTERNAL.test(p)).join("; ");
    for (const [re, to] of REASONS) out = out.replace(re, to);
    return out.charAt(0).toUpperCase() + out.slice(1);
  }

  // A notable find: set, rare, unique, crafted or a rune (runes have normal quality, so only their name tells). "" otherwise.
  const NOTABLE = { 5: "set", 6: "rare", 7: "unique", 8: "crafted" };
  const findRank = (e) => NOTABLE[e.q] || (/\bRune$/.test(e.item || "") ? "rune" : "");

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
        const q = QUALITY[e.q] || "", good = e.q >= 4 && e.q <= 8, rank = findRank(e);
        const text = e.item === "Item" ? `Picked up ${q ? q + " " : ""}item` : `Picked up ${clean(e.item)}${good ? ` (${q})` : ""}`;
        return { icon: "gem", text, tone: rank || "minor", key: !!rank, group: "loot" };
      }
      default: return { icon: "dot", text: String(e.k || ""), tone: "minor", key: false, group: "other" };
    }
  }

  // What a map mark means to the player. Returns {kind: "exit"|"spawn"|"waypoint"|"stairs", label}.
  function markInfo(m) {
    const label = cleanName(m.label || "");
    if (m.k === "npc" || m.k === "stash") return { kind: m.k, label };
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

  return { reasonText, TAIL, formatClock, framesAt, Playback, LiveClock, LiveMap, LiveStore, anchorAt, anchorTime, chapterAt, buildArea, describe, findRank, markInfo, actOf, paletteFor, pageTitle, cleanName, REVEAL };
});
