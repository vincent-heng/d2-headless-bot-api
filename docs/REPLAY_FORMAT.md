# Replay format v2

One JSON file, written by the recorder ([`recorder/`](../recorder)) and read by [`viewer/replay_viewer.html`](../viewer/replay_viewer.html). [`recorder/check_replay.py`](../recorder/check_replay.py) validates a file. Version 1 files, with a single `map` object instead of `areas`, still load in the viewer and the checker.

```
{ "v": 2,
  "meta":   { "title": "...", "fps": 25 },
  "areas":  [ { "id": 1, "area": "<name>", "origin": [ox, oy], "w": W, "h": H,
                "rows": ["0011...", ...],
                "marks": [ { "x": 0, "y": 0, "k": "spawn" | "exit", "label": "..." } ] } ],
  "frames": [ { "a": 0, "t": 0.0, "x": 0, "y": 0, "hp": 55, "mhp": 55, "mp": 10, "mmp": 10, "xp": 0, "lvl": 1,
                "mon": [ [id, "name", x, y, hp, maxhp], ... ] } ],
  "events": [ { "t": 0.0, "a": 0, "k": "kill" | "area" | "level" | "done", ... } ] }
```

## Fields

- `meta.fps`: engine frames per game second (25).
- `areas[]`: one entry per level the character visited, in order of first visit. `id` is the level id, `area` its name from your own game files.
  - `g` (a recording of several games): the game this area belongs to, from 0. Area `id` is `1000 * g + level id`, so two games never share an area even when they visited the same level with different map seeds. The viewer draws only the map, trail and marks of the current game: a new game starts with a fresh map.
  - `rows`: `h` strings of `w` characters, row = y, character = x. `"0"` is walkable, `"1"` is blocked or was never loaded.
  - `origin`: engine coordinates of cell (0, 0). All areas share one engine coordinate system, so the viewer draws each area at its origin on one canvas.
  - `marks`: `spawn` is the first position seen in the area (labelled `Spawn` in the first area, `Arrival` in the others). `exit` marks are where the character actually left the area (`To <area>`) and every warp of the level (`Warp 0`, `Warp 1`, ...; not necessarily the exit taken). A mark closer than 5 cells to an earlier one is dropped.
- `frames[]`: sorted by `t`. `a` is the index of the frame's area in `areas`. `x`, `y` are engine coordinates minus that area's origin. Life and mana are whole points. `mon` lists the monsters within 18 engine units of the player, with their real maximum life.
- `events[]`: sorted by `t`, `a` as in frames.
  - `kill`: `type` (monster name), `xp`, `x`, `y`. The experience of a kill shows up in a later frame, so each experience gain is attached to the latest earlier kill that has none yet.
  - `area`: `name`, when the character enters an area. Just before it, `leave`: `name` of the area left (same `t`: the headless server changes level within one frame, there is no loading screen to time; a real client would show one). The viewer logs them as "Left" and "Entered".
  - `level`: `lvl`, when the character reaches a new level.
  - `done`: `name`, the end of the run.
  - `exit` and `join` (a recording of several games, `BOT_STAGE=R`): `name`, when the character leaves a game and when it joins the next one. They have the same `t`: the next game starts where the last one ended on the timeline, and its first area event follows. A new game starts in town again.
  - `gold`: `amount`, when the gold of the character rises (a pile picked up).
  - `loot`: `item` (the item's name as the game shows it, read from your game files: `Boots`, `Glimmering Short Staff of Energy`; `Item` in a schematic replay) and `q`, the item quality (1 low, 2 normal, 3 superior, 4 magic, 5 set, 6 rare, 7 unique, 8 crafted; 0 unknown), when a new item shows up in the character's bags (the recorder compares `bot_items` at every scan, every 5 engine frames; the starting kit is ignored). The viewer's **Items** menu shows all of them, only set, rare, unique and crafted ones, or none, in the log and in the counter.
  - The viewer also displays `potion` (`kind`: `hp` or `mp`) and `chicken` events. They are optional; this recorder does not write them.

## Time and sampling

- `t` is game seconds since the first frame: engine frames / 25. It does not depend on the speed of the run (`SPEED`, [`SPEED.md`](SPEED.md)).
- The recorder scans the game every 5 engine frames (`BOT_REC_STRIDE`), and also whenever the bot moves to its next task. It stores a frame every 0.5 game seconds (`BOT_REC_STEP`) and always stores the final state.
- It reads a collision window of 321 x 321 cells around the player once per game second and merges it into the map of the level, so the map grows as the character explores.
- `BOT_REC_TITLE` is appended to the title; `BOT_REPLAY` is the output file (default `replay.json`); `BOT_REC_SCHEMATIC=1` writes a schematic replay (last section).

## Validation

`check_replay.py` fails when the version is not 1 or 2, an area's rows do not match `w` and `h`, frames are not sorted, a frame or event names an unknown area, or fewer than 95% of the frames stand on a walkable cell. It warns when an area is larger than 300 cells in one dimension.

## Schematic replays and the replay bank

Why `Area 1` and not `Blood Moor`: names and maps come from the game's data files, which this repository must not contain. A replay recorded without `BOT_REC_SCHEMATIC=1`, for instance with `scripts/record_bank.sh --full` into `replays/local/`, has the real level, monster and item names and the real collision map; only the committed bank is schematic.

Recorded as usual, a replay holds your game's own data: level names, monster names and the collision map of every level the character visited. With `BOT_REC_SCHEMATIC=1` the recorder writes none of it:

- areas are called `Area <level id>` and monsters `Monster <class id>`;
- `rows` is only a corridor, 3 cells wide on each side, along the path the character walked, in a box that is that path plus a margin of 4 cells. Every frame stands on a walkable cell by construction, and the viewer still draws walls as the character discovers them;
- the only marks are `Spawn` or `Arrival` (first position in the area) and the exit to the next area; the level's warps are not written.

What remains is the character's path, life, mana, experience, the monsters around it (class number, position, life) and the kills: numbers, not game files.

[`replays/`](../replays) holds one such replay per class (Barbarian, Necromancer, Sorceress), each a few kilobytes, `RunsDemo.json` (the Barbarian kills 10 monsters, leaves, joins a new game with another map seed and the same character and kills 10 more, `BOT_STAGE=R`), `LootRun.json` (kills, then picks up what the monsters drop, `BOT_STAGE=K`), and `LootDemo.json`: the Sorceress dropping items of every quality at her feet and picking them up (`BOT_STAGE=L`), recorded with its `loot` events so that the Items menu has something to filter. Rebuild them with `scripts/record_bank.sh` (it needs your own game files, runs the example bot with a fixed seed per class, validates each replay and refuses one over 200 kB). The viewer's **Bank** menu loads them when the repository is served over HTTP (`python3 -m http.server`, then open `/viewer/replay_viewer.html`); from a `file://` page the browser blocks the request, and **Load replay** opens the same files.
