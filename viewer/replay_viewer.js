"use strict";
// Replay viewer: a parchment map drawn in the style of a Diablo II automap, a journal and a player bar.
// Clock, refresh and discovery logic is in replay_core.js (tested in node). Text is only ever set with textContent.
(function () {
  const RC = ReplayCore;
  const $ = (id) => document.getElementById(id);
  function el(tag, cls, text) { const e = document.createElement(tag); if (cls) e.className = cls; if (text !== undefined) e.textContent = text; return e; }
  function icon(name) {    // from the sprite inlined in the page
    const svg = document.createElementNS("http://www.w3.org/2000/svg", "svg"), use = document.createElementNS("http://www.w3.org/2000/svg", "use");
    svg.setAttribute("class", "icon"); svg.setAttribute("aria-hidden", "true"); use.setAttribute("href", "#i-" + name); svg.append(use);
    return svg;
  }
  const q = new URLSearchParams(location.search);
  const src = q.get("src"), token = q.get("token"), feed = q.get("feed"), live = !!feed || q.get("live") === "1", at = q.get("at"), into = Math.max(0, parseFloat(q.get("t")) || 0);   // at: a game, t: seconds into it

  // ---- state -----------------------------------------------------------------------------------------
  // feed: a server that sends the game in small parts while it is played (docs/REPLAY_FORMAT.md, "Live tail"); live=1: a replay
  // file that grows. Both play a few seconds behind the game, at normal speed.
  const play = new RC.Playback({ live, speed: live ? 1 : 5 });
  let store = feed ? new RC.LiveStore() : null;      // null again once the person opens a file instead
  const wall = () => performance.now() / 1000;
  let replay = null, frames = [], events = [], areas = [], chapters = [], byArea = [];
  let cum = { kills: [0], items: [0], gold: [0], potions: [0] };
  const areaCache = new Map();
  let sig = "";
  let zoom = Number(localStorage.getItem("d2v_zoom")) || 9;
  const pan = { x: 0, y: 0 };
  let whole = false;     // the whole map of the area on screen, instead of following the character
  let legendOn = localStorage.getItem("d2v_legend") !== "0";
  let filter = "key", visible = [], lis = [], logPos = -2, logFor = null;
  let lastStamp = 0, scrubbing = false;

  // ---- map look: ink on aged paper -------------------------------------------------------------------
  const INK = "#3a2a1a", INK_SOFT = "#6b4f2e", PAPER = "#efe3c0", EMBER = "#a8431a", BLOOD = "#8c2b22", BLUE = "#2f5a7a";
  const FIND_INK = { set: "#1f6b2e", rare: "#7d6200", unique: "#7a4a12", crafted: "#a8501a", rune: "#a8501a" };   // the game's quality colors, dark enough for paper
  const canvas = $("map"), ctx = canvas.getContext("2d");
  const floorCanvas = document.createElement("canvas"), floorCtx = floorCanvas.getContext("2d");
  let paper = null;

  // Deterministic value noise so the paper looks the same on every visit.
  function rng(seed) { return () => { seed = (seed + 0x6d2b79f5) | 0; let t = Math.imul(seed ^ (seed >>> 15), 1 | seed); t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t; return ((t ^ (t >>> 14)) >>> 0) / 4294967296; }; }
  function makePaper() {
    const S = 768, c = document.createElement("canvas");
    c.width = c.height = S;
    const g = c.getContext("2d"), r = rng(20261217);
    g.fillStyle = "#dcc9a0"; g.fillRect(0, 0, S, S);
    const wrapped = (fn) => { for (const dx of [-S, 0, S]) for (const dy of [-S, 0, S]) { g.save(); g.translate(dx, dy); fn(); g.restore(); } };
    // Cloudy tone: small random grids stretched over the sheet, from coarse to fine.
    for (const [cells, alpha] of [[5, 0.35], [11, 0.25], [27, 0.16], [64, 0.1]]) {
      const n = document.createElement("canvas"); n.width = n.height = cells + 1;
      const ng = n.getContext("2d"), img = ng.createImageData(cells + 1, cells + 1);
      for (let i = 0; i < img.data.length; i += 4) { const v = r() < 0.5 ? 255 : 90; img.data[i] = v * 0.62 + 70; img.data[i + 1] = v * 0.5 + 50; img.data[i + 2] = v * 0.3 + 30; img.data[i + 3] = 255; }
      // The last row and column repeat the first ones and the sheet spans their centres, so the tile has no visible seam.
      for (let k = 0; k <= cells; k++) for (let c4 = 0; c4 < 4; c4++) img.data[(k * (cells + 1) + cells) * 4 + c4] = img.data[k * (cells + 1) * 4 + c4];
      for (let k = 0; k <= cells; k++) for (let c4 = 0; c4 < 4; c4++) img.data[(cells * (cells + 1) + k) * 4 + c4] = img.data[k * 4 + c4];
      ng.putImageData(img, 0, 0);
      g.globalAlpha = alpha * 0.5; g.imageSmoothingEnabled = true; g.drawImage(n, 0.5, 0.5, cells, cells, 0, 0, S, S);
    }
    g.globalAlpha = 1;
    // Stains and sun spots.
    for (let i = 0; i < 14; i++) {
      const x = r() * S, y = r() * S, rad = 40 + r() * 120, tone = r() < 0.5 ? "120,80,30" : "170,130,70";
      wrapped(() => { const gr = g.createRadialGradient(x, y, 0, x, y, rad); gr.addColorStop(0, `rgba(${tone},${0.07 + r() * 0.07})`); gr.addColorStop(1, `rgba(${tone},0)`); g.fillStyle = gr; g.fillRect(x - rad, y - rad, rad * 2, rad * 2); });
    }
    // Fibres and specks.
    g.lineWidth = 0.6;
    for (let i = 0; i < 520; i++) {
      const x = r() * S, y = r() * S, a = r() * Math.PI, l = 3 + r() * 11;
      g.strokeStyle = r() < 0.5 ? "rgba(90,60,25,0.10)" : "rgba(255,245,215,0.12)";
      wrapped(() => { g.beginPath(); g.moveTo(x, y); g.lineTo(x + Math.cos(a) * l, y + Math.sin(a) * l * 0.4); g.stroke(); });
    }
    for (let i = 0; i < 700; i++) { g.fillStyle = `rgba(70,45,20,${0.05 + r() * 0.1})`; g.fillRect(r() * S, r() * S, 1, 1); }
    return c;
  }

  // ---- data ------------------------------------------------------------------------------------------
  function isReplay(o) {
    return o && (o.v === 1 || o.v === 2) && (o.v === 2 ? Array.isArray(o.areas) && o.areas.length : !!o.map) && Array.isArray(o.frames) && o.frames.length && Array.isArray(o.events);
  }
  function countFrom(i0) {    // running totals of the journal, from event i0 on
    if (!i0) cum = { kills: [0], items: [0], gold: [0], potions: [0] };
    for (let i = i0; i < events.length; i++) {
      const e = events[i];
      cum.kills.push(cum.kills[i] + (e.k === "kill" ? 1 : 0));
      cum.items.push(cum.items[i] + (e.k === "loot" ? 1 : 0));
      cum.gold.push(cum.gold[i] + (e.k === "gold" ? e.amount || 0 : 0));
      cum.potions.push(cum.potions[i] + (e.k === "potion" ? 1 : 0));
    }
  }
  function ingest(o) {
    const list = o.v === 2 ? o.areas : [o.map];
    const s = [o.frames.length, o.frames[o.frames.length - 1].t, o.events.length, list.length, (o.chapters || []).length].join("|");
    if (s === sig) return false;
    const anchor = replay ? RC.anchorAt(chapters, play.time) : null;
    sig = s;
    replay = o; frames = o.frames; events = o.events; areas = list; chapters = o.chapters || [];
    byArea = areas.map(() => []);
    for (const f of frames) if (byArea[f.a || 0]) byArea[f.a || 0].push(f);
    countFrom(0);
    const duration = frames[frames.length - 1].t || 1;
    if (!play.loaded) {
      let start = null;
      if (at && chapters.length) { const c = chapters.find((m) => String(m.episode) === at); if (c) start = c.t + into; }
      if (play.live) play.clock.note(duration, wall());
      play.start(duration, start, wall());
      play.playing = true;
    } else {
      if (play.live && duration > play.duration) play.clock.note(duration, wall());
      play.update(duration, RC.anchorTime(anchor, chapters));   // never rewinds: the playhead stays where the player is NOW
    }
    return true;
  }
  // Discovery and wall edges of one area, rebuilt only when the area grew.
  function areaMap(i) {
    const a = areas[i], list = byArea[i];
    if (a.map) return a.map;      // a live game keeps its maps up to date itself
    const key = (a.g || 0) + "|" + (a.id != null ? a.id : i), stamp = [a.w, a.h, a.origin, list.length, list.length ? list[list.length - 1].t : 0].join("|");
    let c = areaCache.get(key);
    if (!c || c.stamp !== stamp) { c = Object.assign(RC.buildArea(a, list), { stamp, palette: RC.paletteFor(a.area), first: list.length ? list[0].t : Infinity }); areaCache.set(key, c); }
    return c;
  }

  // ---- drawing helpers -------------------------------------------------------------------------------
  function haloText(g, text, x, y, font, color, align) {
    g.font = font; g.textAlign = align || "center"; g.textBaseline = "alphabetic";
    g.lineJoin = "round"; g.lineWidth = 3.5; g.strokeStyle = "rgba(239,227,192,0.85)"; g.strokeText(text, x, y);
    g.fillStyle = color; g.fillText(text, x, y);
  }
  function glyph(g, kind, x, y) {
    g.save(); g.translate(x, y); g.lineJoin = "round"; g.lineCap = "round";
    const halo = (draw, w) => { g.strokeStyle = "rgba(239,227,192,0.9)"; g.lineWidth = w + 2.5; draw(); g.strokeStyle = INK; g.lineWidth = w; draw(); };
    if (kind === "exit") {     // a doorway
      const door = () => { g.beginPath(); g.moveTo(-5, 5); g.lineTo(-5, -2); g.arc(0, -2, 5, Math.PI, 0); g.lineTo(5, 5); g.closePath(); };
      g.fillStyle = "#c9ae78"; door(); g.fill(); halo(door, 1.4);
      g.fillStyle = INK; g.fillRect(-1.6, 0, 3.2, 5);
    } else if (kind === "stairs") {
      const st = () => { g.beginPath(); g.moveTo(-6, 5); g.lineTo(-6, 2); g.lineTo(-2, 2); g.lineTo(-2, -1); g.lineTo(2, -1); g.lineTo(2, -4); g.lineTo(6, -4); g.lineTo(6, 5); g.closePath(); };
      g.fillStyle = "#c9ae78"; st(); g.fill(); halo(st, 1.3);
    } else if (kind === "waypoint") {
      const ring = () => { g.beginPath(); g.ellipse(0, 0, 8, 4.6, 0, 0, Math.PI * 2); g.stroke(); };
      g.strokeStyle = "rgba(239,227,192,0.9)"; g.lineWidth = 4.5; ring();
      g.strokeStyle = BLUE; g.lineWidth = 1.8; ring();
      g.fillStyle = BLUE; g.beginPath(); g.moveTo(0, -3); g.lineTo(2.6, 0); g.lineTo(0, 3); g.lineTo(-2.6, 0); g.closePath(); g.fill();
    } else if (kind === "npc") {
      g.fillStyle = BLUE; g.strokeStyle = PAPER; g.lineWidth = 1.2;
      g.beginPath(); g.moveTo(0, -4); g.lineTo(3.4, 0); g.lineTo(0, 4); g.lineTo(-3.4, 0); g.closePath(); g.fill(); g.stroke();
    } else if (kind === "stash") {   // a chest
      const box = () => { g.beginPath(); g.moveTo(-6, 4); g.lineTo(-6, -1); g.arc(0, -1, 6, Math.PI, 0); g.lineTo(6, 4); g.closePath(); };
      g.fillStyle = "#c9ae78"; box(); g.fill(); halo(box, 1.3);
      g.fillStyle = INK; g.fillRect(-6, -1, 12, 1.2); g.fillRect(-1.2, -1, 2.4, 3.4);
    } else if (kind === "monster") {
      g.fillStyle = BLOOD; g.strokeStyle = PAPER; g.lineWidth = 1.2;
      g.beginPath(); g.arc(0, 0, 3.4, 0, Math.PI * 2); g.fill(); g.stroke();
    } else if (kind === "kill") {
      halo(() => { g.beginPath(); g.moveTo(-4, -4); g.lineTo(4, 4); g.moveTo(4, -4); g.lineTo(-4, 4); g.stroke(); }, 1.6);
    } else if (kind === "trail") {
      g.strokeStyle = EMBER; g.lineWidth = 1.8; g.setLineDash([3, 3]); g.beginPath(); g.moveTo(-8, 0); g.lineTo(8, 0); g.stroke();
    } else if (kind === "player") {
      const cross = () => { g.beginPath(); g.moveTo(-9, 0); g.lineTo(9, 0); g.moveTo(0, -6); g.lineTo(0, 6); g.stroke(); };
      const ring = () => { g.beginPath(); g.ellipse(0, 0, 12, 6.6, 0, 0, Math.PI * 2); g.stroke(); };
      g.strokeStyle = "rgba(239,227,192,0.9)"; g.lineWidth = 5; cross(); ring();
      g.strokeStyle = EMBER; g.lineWidth = 2.2; cross(); g.lineWidth = 1.5; ring();
    } else {                   // the arrival point
      g.strokeStyle = "rgba(239,227,192,0.9)"; g.lineWidth = 4;
      g.beginPath(); g.arc(0, 0, 4.5, 0, Math.PI * 2); g.stroke();
      g.strokeStyle = INK; g.lineWidth = 1.4; g.beginPath(); g.arc(0, 0, 4.5, 0, Math.PI * 2); g.stroke();
      g.fillStyle = INK; g.beginPath(); g.arc(0, 0, 1.4, 0, Math.PI * 2); g.fill();
    }
    g.restore();
  }
  function ribbon(g, cx, y, text) {
    g.font = '700 21px Alegreya, "Palatino Linotype", Georgia, serif';
    const tw = Math.max(80, g.measureText(text).width), bw = tw / 2 + 26, bh = 17;
    g.lineJoin = "round"; g.lineWidth = 1.6; g.strokeStyle = INK;
    for (const side of [-1, 1]) {   // swallow-tailed ends behind the band
      const x0 = cx + side * (bw - 8), x1 = cx + side * (bw + 28);
      g.fillStyle = "#cdb683";
      g.beginPath(); g.moveTo(x0, y - bh + 7); g.lineTo(x1, y - bh + 7); g.lineTo(x1 - side * 11, y + 7); g.lineTo(x1, y + bh + 7); g.lineTo(x0, y + bh + 7); g.closePath(); g.fill(); g.stroke();
    }
    g.fillStyle = "#ecdfb8"; g.beginPath(); g.rect(cx - bw, y - bh, bw * 2, bh * 2); g.fill(); g.stroke();
    g.fillStyle = INK; g.textAlign = "center"; g.textBaseline = "middle"; g.fillText(text, cx, y + 1);
  }
  function frameBorder(g, W, H) {
    g.strokeStyle = "rgba(58,42,24,0.85)"; g.lineWidth = 2.2; g.strokeRect(10, 10, W - 20, H - 20);
    g.lineWidth = 0.8; g.strokeRect(15, 15, W - 30, H - 30);
    g.fillStyle = "rgba(58,42,24,0.85)";
    for (const [x, y, sx, sy] of [[10, 10, 1, 1], [W - 10, 10, -1, 1], [10, H - 10, 1, -1], [W - 10, H - 10, -1, -1]]) {
      g.beginPath(); g.moveTo(x, y - sy * 6); g.lineTo(x + sx * 6, y); g.lineTo(x, y + sy * 6); g.lineTo(x - sx * 6, y); g.closePath(); g.fill();
      g.beginPath(); g.arc(x + sx * 15, y + sy * 15, 11, sx > 0 ? Math.PI : 0, sx > 0 ? 1.5 * Math.PI : 0.5 * Math.PI, false); g.lineWidth = 0.8; g.stroke();
    }
  }
  function legend(g, W, H) {
    const rows = [["player", "You"], ["monster", "Monster"], ["npc", "Townsperson"], ["stash", "Stash"], ["exit", "Exit"], ["spawn", "Arrival"], ["waypoint", "Waypoint"], ["stairs", "Stairs"], ["kill", "Kill"], ["trail", "Your path"]];
    const w = 156, rh = 21, h = 38 + rows.length * rh, x = 26, y = H - h - 28;
    g.fillStyle = "rgba(236,223,184,0.93)"; g.strokeStyle = INK; g.lineWidth = 1.4; g.beginPath(); g.rect(x, y, w, h); g.fill(); g.stroke();
    g.lineWidth = 0.7; g.strokeRect(x + 4, y + 4, w - 8, h - 8);
    g.fillStyle = INK; g.font = '700 16px Alegreya, Georgia, serif'; g.textAlign = "left"; g.textBaseline = "alphabetic"; g.fillText("Legend", x + 16, y + 26);
    rows.forEach(([k, label], i) => {
      glyph(g, k, x + 28, y + 45 + i * rh);
      g.fillStyle = INK; g.font = '13px "IBM Plex Sans", system-ui, sans-serif'; g.fillText(label, x + 52, y + 49 + i * rh);
    });
  }

  // Where to look and how far to see all of a map on the screen: the box of its floor in screen axes (u = x - y,
  // v = x + y), kept until the map grows.
  function overview(m, W, H) {
    const key = m.gx + "," + m.gy + "," + m.w + "," + m.h + "," + m.nwalls;
    if (!m.box || m.box.key !== key) {
      let u0 = Infinity, u1 = -Infinity, v0 = Infinity, v1 = -Infinity;
      for (let y = 0; y < m.h; y++) for (let x = 0; x < m.w; x++) {
        if (m.disc[y * m.w + x] === Infinity) continue;
        const u = m.gx + x - (m.gy + y), v = m.gx + x + m.gy + y;
        u0 = Math.min(u0, u); u1 = Math.max(u1, u); v0 = Math.min(v0, v); v1 = Math.max(v1, v);
      }
      m.box = { key, u0: u0 - 2, u1: u1 + 2, v0, v1: v1 + 4 };
    }
    const b = m.box;
    if (!(b.u1 > b.u0)) return null;
    const u = (b.u0 + b.u1) / 2, v = (b.v0 + b.v1) / 2;
    return { x: (v + u) / 2, y: (v - u) / 2, z: Math.min(zoom, (W - 40) / (b.u1 - b.u0), (H - 190) * 2 / (b.v1 - b.v0)) };
  }

  // ---- the frame -------------------------------------------------------------------------------------
  function draw() {
    const W = canvas.clientWidth, H = canvas.clientHeight, dpr = window.devicePixelRatio || 1;
    if (!W || !H) return;
    if (canvas.width !== Math.round(W * dpr) || canvas.height !== Math.round(H * dpr)) {
      canvas.width = floorCanvas.width = Math.round(W * dpr); canvas.height = floorCanvas.height = Math.round(H * dpr);
    }
    if (!paper) paper = ctx.createPattern(makePaper(), "repeat");
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    ctx.globalAlpha = 1; ctx.globalCompositeOperation = "source-over";
    ctx.fillStyle = paper; ctx.fillRect(0, 0, W, H);
    if (!replay) { frameBorder(ctx, W, H); return; }

    const t = play.time, at2 = RC.framesAt(frames, t), { a, b } = at2;
    const ia = a.a || 0, ib = b.a || 0, areaA = areas[ia], areaB = areas[ib];
    const game = areaA.g || 0, inGame = (ar) => (ar.g || 0) === game;
    const same = ia === ib, k = same ? at2.k : 0;
    const mapA = areaMap(ia);
    const wx = (f, m) => f.x + m.ox, wy = (f, m) => f.y + m.oy;
    const mapB = same ? mapA : areaMap(ib);
    const px = wx(a, mapA) + (wx(b, mapB) - wx(a, mapA)) * k, py = wy(a, mapA) + (wy(b, mapB) - wy(a, mapA)) * k;
    const view = (whole && overview(mapA, W, H)) || { x: px, y: py, z: zoom };
    const cx = W / 2 + pan.x, cy = H / 2 + pan.y + (whole ? 25 : 0), z = view.z;   // whole map: clear of the gauges above it
    const sx = (x, y) => cx + (x - y - (view.x - view.y)) * z, sy = (x, y) => cy + (x + y - (view.x + view.y)) * z / 2;
    const margin = 24;

    // World bounds of the viewport, to touch only the cells and walls that can be seen.
    const uc = [-margin, W + margin], vc = [-margin, H + margin];
    let bx0 = Infinity, bx1 = -Infinity, by0 = Infinity, by1 = -Infinity;
    for (const X of uc) for (const Y of vc) {
      const u = (X - cx) / z + (view.x - view.y), v = 2 * (Y - cy) / z + (view.x + view.y), x = (u + v) / 2, y = (v - u) / 2;
      bx0 = Math.min(bx0, x); bx1 = Math.max(bx1, x); by0 = Math.min(by0, y); by1 = Math.max(by1, y);
    }

    // Floor wash: opaque tints on their own layer, multiplied onto the paper so the grain shows through.
    floorCtx.setTransform(dpr, 0, 0, dpr, 0, 0); floorCtx.clearRect(0, 0, W, H);
    const wallPath = new Path2D();
    const visited = [];
    for (let i = 0; i < areas.length; i++) {
      if (!inGame(areas[i]) || RC.actOf(areas[i].id) !== RC.actOf(areaA.id)) continue;
      const m = areaMap(i), tm = t - m.base;
      if (m.first > tm) continue;
      visited.push([i, m]);
      const x0 = Math.max(0, Math.floor(bx0 - m.gx)), x1 = Math.min(m.w - 1, Math.ceil(bx1 - m.gx));
      const y0 = Math.max(0, Math.floor(by0 - m.gy)), y1 = Math.min(m.h - 1, Math.ceil(by1 - m.gy));
      const paths = [new Path2D(), new Path2D(), new Path2D()];
      // Seen from far, the speckle of the three tints cannot be told: a row of floor is one shape, a fraction of the work.
      const runs = z < 4;
      const quad = (p, X, Y, n) => { p.moveTo(sx(X, Y), sy(X, Y)); p.lineTo(sx(X + n, Y), sy(X + n, Y)); p.lineTo(sx(X + n, Y + 1), sy(X + n, Y + 1)); p.lineTo(sx(X, Y + 1), sy(X, Y + 1)); p.closePath(); };
      for (let y = y0; y <= y1; y++) {
        const Y = m.gy + y;
        for (let x = x0; x <= x1; x++) {
          if (m.disc[y * m.w + x] > tm) continue;
          const X = m.gx + x;
          if (!runs) { quad(paths[Math.abs((X * 73856093) ^ (Y * 19349663)) % 3], X, Y, 1); continue; }
          let n = 1;
          while (x + n <= x1 && m.disc[y * m.w + x + n] <= tm) n++;
          quad(paths[0], X, Y, n);
          x += n;
        }
      }
      paths.forEach((p, n) => { floorCtx.fillStyle = floorCtx.strokeStyle = m.palette[n]; floorCtx.lineWidth = 1; floorCtx.fill(p); floorCtx.stroke(p); });
      const w = m.walls;
      for (let s = 0; s < m.nwalls; s += 5) {
        if (w[s + 4] > tm) continue;
        const X1 = w[s] + m.ox, Y1 = w[s + 1] + m.oy, X2 = w[s + 2] + m.ox, Y2 = w[s + 3] + m.oy;
        if (X1 < bx0 - 2 || X1 > bx1 + 2 || Y1 < by0 - 2 || Y1 > by1 + 2) continue;
        wallPath.moveTo(sx(X1, Y1), sy(X1, Y1)); wallPath.lineTo(sx(X2, Y2), sy(X2, Y2));
      }
    }
    ctx.globalCompositeOperation = "multiply"; ctx.globalAlpha = 0.78;
    ctx.drawImage(floorCanvas, 0, 0, W, H);
    ctx.globalCompositeOperation = "source-over"; ctx.globalAlpha = 1;

    // Walls: a soft brown shadow under a crisp ink line.
    const lw = Math.min(2.4, Math.max(1.1, z * 0.17));
    ctx.lineCap = "round"; ctx.lineJoin = "round";
    ctx.save(); ctx.translate(0.8, 1.4); ctx.strokeStyle = "rgba(90,60,28,0.28)"; ctx.lineWidth = lw + 2; ctx.stroke(wallPath); ctx.restore();
    ctx.strokeStyle = INK; ctx.lineWidth = lw; ctx.stroke(wallPath);

    // Path of the last stretch, dotted ember.
    const next = at2.index;
    if ($("trail").checked) {
      ctx.setLineDash([3, 4]); ctx.lineWidth = 1.8; ctx.lineCap = "butt";
      const from = Math.max(1, next - 70);
      for (let u = from; u <= next; u++) {
        const f0 = frames[u - 1], f1 = frames[u], i0 = f0.a || 0, i1 = f1.a || 0;
        if (i0 !== i1 || !inGame(areas[i0]) || RC.actOf(areas[i0].id) !== RC.actOf(areaA.id)) continue;
        const m = areaMap(i0);
        ctx.globalAlpha = Math.max(0.12, 1 - (next - u) / 70) * 0.85; ctx.strokeStyle = EMBER;
        ctx.beginPath(); ctx.moveTo(sx(wx(f0, m), wy(f0, m)), sy(wx(f0, m), wy(f0, m))); ctx.lineTo(sx(wx(f1, m), wy(f1, m)), sy(wx(f1, m), wy(f1, m))); ctx.stroke();
      }
      const m = mapA;
      ctx.globalAlpha = 0.85; ctx.beginPath(); ctx.moveTo(sx(wx(a, m), wy(a, m)), sy(wx(a, m), wy(a, m))); ctx.lineTo(sx(px, py), sy(px, py)); ctx.stroke();
      ctx.setLineDash([]); ctx.globalAlpha = 1;
    }

    // Marks of the areas visited so far: exits, arrival points, waypoints, stairs, the people and chest of a town.
    const here = new Set((a.mon || []).map((m) => m[1]));
    // A name that would cover another one is left out (a whole town has many): people and places first, passages last.
    const named = [], rank = (mark) => (mark.k === "npc" || mark.k === "stash" || /waypoint/i.test(mark.label) ? 0 : 1);
    for (const [i, m] of visited) {
      for (const mark of [...(areas[i].marks || [])].sort((p, q) => rank(p) - rank(q))) {
        if (mark.k === "npc" && here.has(mark.label)) continue;     // in view: drawn where they stand now
        const info = RC.markInfo(mark), X = mark.x + m.ox, Y = mark.y + m.oy, x = sx(X, Y), y = sy(X, Y);
        if (x < -40 || y < -40 || x > W + 40 || y > H + 40) continue;
        glyph(ctx, info.kind, x, y);
        if (!info.label) continue;
        ctx.font = 'italic 500 13px Alegreya, Georgia, serif';
        const tw = ctx.measureText(info.label).width;
        if (named.some((u) => Math.abs(u[0] - x) < (u[2] + tw) / 2 + 2 && Math.abs(u[1] - y) < 13)) continue;
        named.push([x, y, tw]);
        haloText(ctx, info.label, x, y - 13, 'italic 500 13px Alegreya, Georgia, serif', INK_SOFT);
      }
    }

    // Monsters and townspeople around the character.
    const showNames = $("names").checked, nextById = new Map((same ? b.mon : []).map((m) => [m[0], m]));
    const used = [];
    for (const m of a.mon || []) {
      const n = nextById.get(m[0]) || m, X = m[2] + mapA.ox + (n[2] - m[2]) * k, Y = m[3] + mapA.oy + (n[3] - m[3]) * k, x = sx(X, Y), y = sy(X, Y);
      const npc = !(n[5] > 0), dead = !npc && n[4] <= 0;
      if (dead) continue;
      glyph(ctx, npc ? "npc" : "monster", x, y);
      if (!npc && n[4] < n[5]) { ctx.fillStyle = "rgba(58,42,24,0.6)"; ctx.fillRect(x - 7, y - 9, 14, 2.4); ctx.fillStyle = BLOOD; ctx.fillRect(x - 7, y - 9, 14 * Math.max(0, n[4] / n[5]), 2.4); }
      if ((npc || showNames) && Math.hypot(x - W / 2, y - H / 2) < Math.min(W, H) * 0.62) {
        ctx.font = '500 12px "IBM Plex Sans", system-ui, sans-serif';
        const tw = ctx.measureText(m[1]).width;
        let ly = y - 13;
        while (used.some((u) => Math.abs(u[0] - x) < (u[2] + tw) / 2 + 4 && Math.abs(u[1] - ly) < 13)) ly -= 13;
        used.push([x, ly, tw]);
        haloText(ctx, clean(m[1]), x, ly, '500 12px "IBM Plex Sans", system-ui, sans-serif', npc ? BLUE : INK);
      }
    }

    // Kills: a cross and the experience, fading for three seconds. Level ups: a ring. Notable finds: their name.
    let lo = 0, hi = events.length, finds = 0;
    while (lo < hi) { const mid = (lo + hi) >> 1; if (events[mid].t < t - 3) lo = mid + 1; else hi = mid; }
    for (let i = lo; i < events.length && events[i].t <= t; i++) {
      const e = events[i], age = t - e.t, ar = areas[e.a || 0];
      if (!ar || !inGame(ar) || RC.actOf(ar.id) !== RC.actOf(areaA.id)) continue;
      const m = areaMap(e.a || 0);
      if (e.k === "kill" && e.x != null) {
        const x = sx(e.x + m.ox, e.y + m.oy), y = sy(e.x + m.ox, e.y + m.oy);
        ctx.globalAlpha = 1 - age / 3; glyph(ctx, "kill", x, y);
        if (e.xp) haloText(ctx, "+" + e.xp, x, y - 8 - age * 5, '600 12px "IBM Plex Sans", system-ui, sans-serif', EMBER);
        ctx.globalAlpha = 1;
      } else if (e.k === "level" && age < 2) {
        ctx.globalAlpha = 1 - age / 2; ctx.strokeStyle = EMBER; ctx.lineWidth = 2;
        ctx.beginPath(); ctx.ellipse(sx(px, py), sy(px, py), 14 + age * 26, 7 + age * 13, 0, 0, Math.PI * 2); ctx.stroke(); ctx.globalAlpha = 1;
      } else if (e.k === "loot" && RC.findRank(e)) {
        ctx.globalAlpha = 1 - age / 3;
        haloText(ctx, clean(e.item), sx(px, py), sy(px, py) - 22 - age * 5 - 15 * finds++, '700 13px "IBM Plex Sans", system-ui, sans-serif', FIND_INK[RC.findRank(e)]);
        ctx.globalAlpha = 1;
      }
    }

    glyph(ctx, "player", sx(px, py), sy(px, py));

    // Edge burn, frame and the area banner, last so they sit over the map.
    const burn = ctx.createRadialGradient(W / 2, H / 2, Math.min(W, H) * 0.42, W / 2, H / 2, Math.max(W, H) * 0.78);
    burn.addColorStop(0, "rgba(70,40,12,0)"); burn.addColorStop(1, "rgba(70,40,12,0.38)");
    ctx.fillStyle = burn; ctx.fillRect(0, 0, W, H);
    frameBorder(ctx, W, H);
    const place = clean((k > 0.5 ? areaB : areaA).area || "");
    if (place) ribbon(ctx, W / 2, H - 38, place);
    if (legendOn && W > 620 && H > 480) legend(ctx, W, H);

    hud(a, k > 0.5 ? areaB : areaA);
  }
  const clean = RC.cleanName;

  // ---- hud, journal, player bar ----------------------------------------------------------------------
  const pct = (v, m) => (m > 0 ? Math.max(0, Math.min(100, (100 * v) / m)) : 0);
  const lastHud = {};
  function setText(id, v) { if (lastHud[id] !== v) { lastHud[id] = v; $(id).textContent = v; } }
  function hud(f, area) {
    setText("place", clean(area.area || ""));
    setText("charline", `Level ${f.lvl}, ${Number(f.xp).toLocaleString("en-US")} xp`);
    setText("lifetext", `${f.hp} / ${f.mhp}`); setText("manatext", `${f.mp} / ${f.mmp}`);
    $("lifebar").style.width = pct(f.hp, f.mhp) + "%"; $("manabar").style.width = pct(f.mp, f.mmp) + "%";
    const n = eventIndex() + 1, bits = [`${cum.kills[n]} kills`, `${cum.items[n]} items`];
    if (cum.gold[n]) bits.push(`${cum.gold[n].toLocaleString("en-US")} gold`);
    setText("counters", bits.join(" · "));
  }
  function eventIndex() {   // last event at or before the playhead
    let lo = -1, hi = events.length - 1;
    while (lo < hi) { const mid = (lo + hi + 1) >> 1; if (events[mid].t <= play.time) lo = mid; else hi = mid - 1; }
    return lo;
  }
  const keep = (e) => { const d = RC.describe(e); return filter === "all" || (filter === "key" && d.key) || d.group === filter; };
  function logItem(i) {
    const e = events[i], d = RC.describe(e), li = el("li", "k-" + (d.tone || "plain") + (d.tone === "minor" ? " k-minor" : ""));
    li.append(icon(d.icon), el("span", "tx", d.text), el("time", "", RC.formatClock(e.t - play.begin)));
    li.tabIndex = 0;
    li.onclick = () => { play.seek(e.t - 1); };
    li.onkeydown = (ev) => { if (ev.key === "Enter" || ev.key === " ") { ev.preventDefault(); li.click(); } };
    li.dataset.i = i;
    return li;
  }
  function buildLog() {
    const log = $("log"), n0 = logFor ? logFor.n : 0;
    // Live refresh: keep the rows already there and add the new ones, unless the filter or the history changed.
    if (logFor && logFor.filter === filter && logFor.begin === play.begin && n0 <= events.length && n0 > 0 && logFor.t === events[n0 - 1].t && logFor.k === events[n0 - 1].k) {
      for (let i = n0; i < events.length; i++) if (keep(events[i])) { visible.push(i); const li = logItem(i); lis.push(li); log.append(li); }
    } else {
      visible = []; lis = [];
      const frag = document.createDocumentFragment();
      for (let i = 0; i < events.length; i++) if (keep(events[i])) { visible.push(i); const li = logItem(i); lis.push(li); frag.append(li); }
      log.replaceChildren(frag);
      if (!visible.length) { const li = el("li", "empty", "Nothing here yet."); log.append(li); }
      logPos = -2;
    }
    logFor = { n: events.length, filter, begin: play.begin, t: events.length ? events[events.length - 1].t : 0, k: events.length ? events[events.length - 1].k : "" };
    setText("logcount", visible.length ? String(visible.length) : "");
  }
  function syncLog() {
    const ei = eventIndex();
    let lo = -1, hi = visible.length - 1;       // last visible row at or before the playhead
    while (lo < hi) { const mid = (lo + hi + 1) >> 1; if (visible[mid] <= ei) lo = mid; else hi = mid - 1; }
    if (lo === logPos) return;
    const from = logPos < -1 ? 0 : Math.min(lo, logPos), to = logPos < -1 ? lis.length - 1 : Math.max(lo, logPos);
    for (let i = Math.max(0, from); i <= Math.min(to, lis.length - 1); i++) { lis[i].classList.toggle("future", i > lo); lis[i].classList.toggle("current", i === lo); }
    logPos = lo;
    if (lo >= 0 && lis[lo]) {
      const box = $("log").parentElement, row = lis[lo];
      if (row.offsetTop < box.scrollTop + 40 || row.offsetTop > box.scrollTop + box.clientHeight - 40) box.scrollTop = row.offsetTop - box.clientHeight / 2;
    }
  }
  function syncBar() {
    const playing = play.playing;
    const btn = $("play"); if (btn.dataset.state !== String(playing)) {
      btn.dataset.state = String(playing); btn.setAttribute("aria-label", playing ? "Pause" : "Play");
      btn.replaceChildren(icon(playing ? "pause" : "play"));
    }
    if (!scrubbing) $("timeline").value = Math.round(((play.time - play.begin) / (play.duration - play.begin)) * 1000);
    setText("clock", RC.formatClock(play.time - play.begin)); setText("total", RC.formatClock(play.duration - play.begin));
    const c = RC.chapterAt(chapters, play.time), chip = $("chaptername");
    const label = c ? c.title + (c.state ? ", " + c.state : "") : "";
    if (setTextChip(label)) { chip.hidden = !label; }
    if (live) { const edge = play.following, g = $("golive"); g.hidden = !play.live || (feed && !running); g.classList.toggle("on", edge); g.lastElementChild.textContent = edge ? "Live" : "Go live"; }
    const speed = play.following ? 1 : play.speed;      // the game being played goes at its own speed
    document.querySelectorAll("#speed button").forEach((x) => x.classList.toggle("on", Number(x.dataset.speed) === speed));
    $("recenter").hidden = !(pan.x || pan.y);
  }
  let chipLabel = "";
  function setTextChip(label) { if (label === chipLabel) return false; chipLabel = label; $("chaptername").textContent = label; return true; }
  let ticksFor = "";
  function drawTicks() {
    const box = $("ticks"), key = JSON.stringify([chapters, play.begin]), place = (c) => (100 * (c.t - play.begin) / (play.duration - play.begin)) + "%";
    if (key === ticksFor) { chapters.forEach((c, i) => { box.children[i].style.left = place(c); }); return; }
    ticksFor = key;
    box.replaceChildren();
    chapters.forEach((c) => {
      const b = el("button", "tick"); b.style.left = place(c); b.title = c.title + (c.state ? ", " + c.state : "");
      b.setAttribute("aria-label", "Jump to " + b.title); b.onclick = () => play.seek(c.t);
      box.append(b);
    });
  }

  // ---- loop, loading ---------------------------------------------------------------------------------
  function frame(stamp) {
    const dt = Math.min(0.5, Math.max(0, (stamp - lastStamp) / 1000));
    lastStamp = stamp;
    if (replay) {
      if (!store || ready()) play.advance(dt, wall());
      if (frames.length) { draw(); syncLog(); }
      syncBar();
      if (store) liveMessage();
    } else draw();
    requestAnimationFrame(frame);
  }
  function say(text, retry) {
    const m = $("message"); m.replaceChildren();
    if (text) m.append(el("span", "", text));
    if (retry) { const b = el("button", "secondary small", "Try again"); b.onclick = retry; m.append(b); }
    m.hidden = !text;
  }
  function get() {
    const url = src + (token ? (src.indexOf("?") >= 0 ? "&" : "?") + "token=" + encodeURIComponent(token) : "");
    return fetch(url, { credentials: "same-origin" }).then((r) => (r.ok ? r.json() : Promise.reject(r.status)));
  }
  function applyData(o, fresh) {
    if (!isReplay(o)) throw new Error("not a replay");
    if (fresh) { sig = ""; play.begin = 0; replay = null; chapters = []; play.loaded = false; areaCache.clear(); logFor = null; pan.x = pan.y = 0; }
    const changed = ingest(o);
    if (changed) {
      document.title = RC.pageTitle(o.meta) + " · Replay viewer";
      setText("title", RC.pageTitle(o.meta));
      drawTicks(); buildLog(); say("");
    }
    return changed;
  }
  function load() {
    say("Loading the replay…");
    return get().then(applyData).catch((e) => {
      if (live && e === 404) say("Waiting for the first moments of this game…");
      else say("Could not load this replay.", load);
      return false;
    });
  }
  let quiet = 0;
  function poll() {      // one request at a time; slower after a few refreshes that brought nothing new
    const wait = (src.indexOf("all=1") >= 0 ? 10000 : 5000) * (quiet > 4 ? 4 : 1);
    setTimeout(() => {
      if (document.hidden) return poll();
      get().then((o) => { quiet = applyData(o) ? 0 : quiet + 1; }).catch(() => {}).then(poll);
    }, wait);
  }

  // ---- live feed -------------------------------------------------------------------------------------
  // GET feed?after=<part>&id=<feed>&rev=<n> answers as soon as there is a part after that one (the server holds the request),
  // so every part comes once and at once. The past of the games is loaded from their own addresses, when it is needed.
  let running = false, feedId = "", lastPart = null, rev = null, lastReply = -Infinity, resumed = true, sound = null, noteFor = null, sleeping = null, holdSince = 0;
  const pause = (s) => new Promise((done) => { const t = setTimeout(done, s * 1000); sleeping = () => { clearTimeout(t); done(); }; });
  function withToken(url) { return url + (token ? (url.indexOf("?") >= 0 ? "&" : "?") + "token=" + encodeURIComponent(token) : ""); }
  function sameOrigin(url) { try { const u = new URL(url, location.href); return /^https?:$/.test(u.protocol) && u.origin === location.origin; } catch (e) { return false; } }
  function getJson(url, seconds) {
    sound = new AbortController();
    const stop = sound, t = setTimeout(() => stop.abort(), seconds * 1000);     // a phone that changed network never hears from the old connection
    return fetch(withToken(url), { credentials: "same-origin", signal: stop.signal })
      .then((r) => (r.ok ? r.json() : Promise.reject(r.status))).finally(() => clearTimeout(t));
  }
  function changed(how) {
    frames = store.frames; events = store.events; areas = store.areas;
    chapters = store.chapters();
    play.begin = store.begin();
    if (play.loaded) play.update(store.end());
    if (how === "append") countFrom(cum.kills.length - 1); else if (how) countFrom(0);
    if (how) buildLog();
    if (play.loaded) drawTicks();
  }
  function takeFeed(o) {
    if (!store) return;
    const now = wall(), late = resumed || o.fresh || now - lastReply > 45;      // late: the parts waited for the page, not the page for them
    if (o.fresh) for (const g of store.games) if (!g.frames.length || g.state === "running") g.loaded = false;    // parts were missed: read the game again
    feedId = o.id; lastPart = o.last; rev = o.rev; lastReply = now; resumed = false;
    if (o.games) {
      running = o.running;
      store.setGames(o.games);
      setText("title", RC.pageTitle({ title: o.title })); document.title = RC.pageTitle({ title: o.title }) + " · Replay viewer";
    }
    let how = "";
    if (late) { play.clock.cut(); noteFor = null; }
    for (const p of o.parts || []) {
      const h = store.add(p.episode, p.replay), g = store.game(p.episode), f = p.replay.frames || [];
      if (h && how !== "rebuild") how = h;
      if (!f.length || g.base == null) continue;
      if (noteFor !== p.episode) { if (noteFor != null) play.clock.cut(); noteFor = p.episode; }
      play.clock.note(g.base + f[f.length - 1].t, late ? now - p.age : now, g.base + f[0].t);
    }
    for (const g of store.games) if (g.frames.length && g.frames[0].lt < 3 && g.state === "running" && !g.stored) g.loaded = true;   // whole already
    changed(how);
    if (!play.loaded && (chapters.length || frames.length)) {
      const wanted = at ? store.games.find((g) => String(g.episode) === at && g.base != null) : null, last = store.games.filter((g) => g.base != null).pop();
      const from = wanted && (into || !(running && wanted.state === "running")) ? wanted.base + into : running ? null : last.base;
      play.start(store.end(), from, now);
      play.playing = true;
      replay = store;
      drawTicks(); buildLog(); say("");
    } else if (late && play.following) play.sync(now);
    if (running && !document.hidden) { const g = store.games[store.games.length - 1]; if (g) loadGame(g); }
  }
  let loading = null;
  function loadGame(g) {      // the stored part of one game; one at a time
    if (loading || g.loaded || !g.stored || !g.src || !sameOrigin(g.src) || wall() < (g.retry || 0)) return;
    loading = g;
    fetch(withToken(g.src), { credentials: "same-origin" }).then((r) => (r.ok ? r.json() : Promise.reject(r.status))).then((o) => {
      g.loaded = true;
      if (store) changed(isReplay(o) ? store.add(g.episode, o) : "");
    }).catch((e) => { g.retry = wall() + 5; if (e === 404) g.loaded = true; }).then(() => { loading = null; });
  }
  // False while the playhead is in a game that is not here yet.
  function ready() {
    const g = store.at(play.time);
    if (!g || play.following) return true;
    if (!g.loaded) loadGame(g);
    else { const next = store.at(g.base + g.end + 2); if (next && next !== g && play.playing && g.base + g.end - play.time < 20 * play.speed) loadGame(next); }
    return g.loaded || !g.stored;
  }
  let shownMessage = "";
  function liveMessage() {
    const now = wall(), newest = store.games[store.games.length - 1];
    let text = "";
    if (!ready()) text = "Loading this game…";
    else if (play.following && play.holding && play.playing) {
      if (!holdSince) holdSince = now;
      if (now - holdSince > 1.5) text = !running ? "The character is not playing right now." : !newest || newest.state !== "running" || !newest.frames.length ? "The next game is starting…" : "Waiting for the next moments…";
    } else holdSince = 0;
    if (text !== shownMessage) { shownMessage = text; say(text); }
  }
  async function follow() {
    let fails = 0;
    say("Loading the replay…");
    while (store) {
      if (document.hidden) { resumed = true; await pause(3600); continue; }
      const known = lastPart == null ? "" : "after=" + lastPart + "&id=" + encodeURIComponent(feedId) + "&rev=" + rev;
      try {
        const o = await getJson(feed + (known ? (feed.indexOf("?") >= 0 ? "&" : "?") + known : ""), 35);
        fails = 0;
        takeFeed(o);
        if (!play.loaded) say("Waiting for the first moments of this game…");
        await pause(0.2);         // never a tight loop, whatever the server answers
      } catch (e) {
        if (document.hidden || (e && e.name === "AbortError" && resumed)) continue;
        if (e === 401 || e === 403) { say("Sign in on the game page to watch, then open this page again."); return; }
        if (!play.loaded && fails) say("Could not load this replay. Trying again…");
        await pause(Math.min(document.hidden || fails > 20 ? 10 : 2, ++fails * 0.5));     // the reserve lasts a few seconds: try again soon
      }
    }
  }
  // A hidden page neither draws nor downloads. Shown again, it asks at once and goes back to the live position.
  if (feed) addEventListener("online", () => { if (sleeping) sleeping(); });
  if (feed) document.addEventListener("visibilitychange", () => { resumed = true; if (sound) sound.abort(); if (sleeping) sleeping(); });

  // ---- controls --------------------------------------------------------------------------------------
  function setZoom(v) { zoom = Math.max(4, Math.min(28, v)); localStorage.setItem("d2v_zoom", String(zoom)); }
  function setWhole(v) { whole = v; pan.x = pan.y = 0; $("overview").setAttribute("aria-pressed", String(v)); }
  function setLegend(v) { legendOn = v; localStorage.setItem("d2v_legend", v ? "1" : "0"); $("legendbtn").setAttribute("aria-pressed", String(v)); }
  function togglePlay() { if (!play.playing && play.time >= play.duration - 0.05 && !live) play.seek(play.begin); play.playing = !play.playing; if (!play.playing) play.following = play.holding = false; }
  $("play").onclick = togglePlay;
  // Several games on one timeline: the start is the one of the game on screen.
  const gameStart = () => { const g = store && store.at(play.time); return g ? g.base : play.begin; };
  $("restart").onclick = () => { play.seek(gameStart()); play.playing = true; };
  $("zoomin").onclick = () => { setWhole(false); setZoom(zoom * 1.2); };
  $("zoomout").onclick = () => { setWhole(false); setZoom(zoom / 1.2); };
  $("recenter").onclick = () => setWhole(false);
  $("overview").onclick = () => setWhole(!whole);
  $("legendbtn").onclick = () => setLegend(!legendOn);
  $("golive").onclick = () => play.goLive(wall());
  $("filter").onchange = (e) => { filter = e.target.value; logFor = null; buildLog(); };
  $("speed").onclick = (e) => { const s = Number(e.target.dataset && e.target.dataset.speed); if (s) { play.speed = s; if (!live) localStorage.setItem("d2v_speed", String(s)); } };
  const tl = $("timeline");
  tl.oninput = () => play.seek(play.begin + (tl.value / 1000) * (play.duration - play.begin));
  tl.onpointerdown = () => { scrubbing = true; };
  addEventListener("pointerup", () => { scrubbing = false; });
  canvas.addEventListener("wheel", (e) => { e.preventDefault(); setZoom(zoom * (e.deltaY < 0 ? 1.1 : 1 / 1.1)); }, { passive: false });
  let drag = null;
  canvas.addEventListener("pointerdown", (e) => { drag = { x: e.clientX, y: e.clientY, px: pan.x, py: pan.y }; canvas.setPointerCapture(e.pointerId); canvas.classList.add("drag"); });
  canvas.addEventListener("pointermove", (e) => { if (drag) { pan.x = drag.px + e.clientX - drag.x; pan.y = drag.py + e.clientY - drag.y; } });
  const endDrag = () => { drag = null; canvas.classList.remove("drag"); };
  canvas.addEventListener("pointerup", endDrag); canvas.addEventListener("pointercancel", endDrag);
  addEventListener("keydown", (e) => {
    if (!replay || e.target.tagName === "SELECT" || e.target.tagName === "INPUT" && e.target.type === "range" && /Arrow|Home|End/.test(e.key) || e.ctrlKey || e.metaKey || e.altKey) return;
    const step = e.shiftKey ? 30 : 5;
    if (e.code === "Space" && e.target.tagName !== "BUTTON") { e.preventDefault(); togglePlay(); }
    else if (e.key === "ArrowRight") { e.preventDefault(); play.seek(play.time + step); }
    else if (e.key === "ArrowLeft") { e.preventDefault(); play.seek(play.time - step); }
    else if (e.key === "Home") play.seek(gameStart());
    else if (e.key === "End") { if (live) play.goLive(wall()); else play.seek(play.duration); }
    else if (e.key === "+" || e.key === "=") { setWhole(false); setZoom(zoom * 1.2); }
    else if (e.key === "-") { setWhole(false); setZoom(zoom / 1.2); }
    else if (e.key === "0") setWhole(false);
    else if (e.key === "m" || e.key === "M") setWhole(!whole);
    else if (e.key === "l" || e.key === "L") setLegend(!legendOn);
    else if (e.key === "]" || e.key === "[") { const sp = [1, 5, 20, 100], i = sp.indexOf(play.speed); play.speed = sp[Math.max(0, Math.min(3, i + (e.key === "]" ? 1 : -1)))]; }
  });

  // ---- start -----------------------------------------------------------------------------------------
  setLegend(legendOn);
  const savedSpeed = Number(localStorage.getItem("d2v_speed"));
  if (!live && [1, 5, 20, 100].includes(savedSpeed)) play.speed = savedSpeed;
  // A replay a person chose (file, bank, demo) replaces the current one; it plays from the start and does not poll.
  function openLocal(o) { try { store = null; play.live = false; applyData(o, true); play.playing = true; } catch (e) { say("This is not a replay file: expected replay JSON (v 2 with areas, or v 1 with map). See docs/REPLAY_FORMAT.md."); } }
  $("demo").onclick = () => openLocal(demoReplay());
  $("file").onchange = (e) => {
    const f = e.target.files[0]; if (!f) return;
    const r = new FileReader();
    r.onload = () => { try { openLocal(JSON.parse(r.result)); } catch (err) { say("Could not read this file as JSON."); } };
    r.readAsText(f);
  };
  $("bank").onchange = (e) => {    // replays/<Name>.json next to the viewer's folder: needs the repository served over HTTP
    const name = e.target.value; if (!name) return;
    fetch("../replays/" + name + ".json").then((r) => { if (!r.ok) throw new Error(r.status); return r.json(); }).then(openLocal)
      .catch(() => say("Could not fetch replays/" + name + ".json. Serve the repository over HTTP (python3 -m http.server), or use Open file."));
  };
  // ?src= must be on this page's own origin; anything else is refused.
  const ok = !!(feed || src) && sameOrigin(feed || src);
  if (!ok) { if (feed || src) say("This replay address is not allowed."); else openLocal(demoReplay()); requestAnimationFrame(frame); return; }
  (document.fonts && document.fonts.load ? Promise.all([document.fonts.load('700 21px Alegreya'), document.fonts.load('400 13px "IBM Plex Sans"')]).catch(() => {}) : Promise.resolve())
    .then(() => (feed ? follow() : load().then(() => { if (live) poll(); })));
  requestAnimationFrame(frame);
})();
