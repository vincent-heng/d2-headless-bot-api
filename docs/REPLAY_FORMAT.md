# Replay format v2

One JSON file written by `recorder/recorder.cpp` and read by `viewer/replay_viewer.html` (open the file in a browser, then load a replay). `recorder/recorder.py check <file>` validates a replay (v1 files, with a single `map`, still load).

```
{ "v": 2,
  "meta":   { "title": "...", "fps": 25 },
  "areas":  [ { "id": 1, "area": "<name>", "origin": [ox, oy], "w": W, "h": H,
                "rows": ["0011...", ...],          // H strings of W chars: "0" free, "1" blocked or not loaded
                "marks": [ { "x":, "y":, "k": "spawn|exit", "label": "..." } ] } ],
  "frames": [ { "a": <area index>, "t": <game seconds>, "x":, "y":, "hp":, "mhp":, "mp":, "mmp":, "xp":, "lvl":,
                "mon": [ [id, "name", x, y, hp, maxhp], ... ] } ],
  "events": [ { "t":, "a":, "k": "kill|area|level|done", ... } ] }
```

## Units and rules
- `t` is game seconds (ticks / 25); a frame is stored every 0.5 s.
- `x`, `y` are engine coordinates (the unit of `bot_collision`) minus the origin of the frame's area. Add `origin` back to get engine coordinates. All areas share one engine coordinate system, so the viewer draws every visited area at its origin on one canvas.
- Life and mana are whole points (stat >> 8). `maxhp` of a monster is the highest life seen for that id (the real maximum is not exposed).
- Monsters are the ones within 18 units of the player.
- Events: `kill` (type, xp, x, y; the xp gain arrives in a later frame and is attached to the latest earlier kill without xp), `area` (name), `level` (lvl), `done` (name).
- Marks closer than 5 cells to another mark are dropped. `exit` marks are where the character actually left the area, plus the first warp of the level (`bot_level_point`, which is not always the exit used).
- The check requires at least 95% of the frames to be on a walkable cell.
- Monster and level names come from your own game files (`recorder.py names replay_names.tsv`); the generated TSV is not committed.
