# d2-headless-bot-api

A small C++ API to write bots for a **headless Diablo II (Lord of Destruction 1.14d) server**, running in-process on top of [Redivivus](https://github.com/jaenster/redivivus). It gives a bot what a client cannot see: exact state reads from the engine, plus actions sent as ordinary client packets.

- **State reads** (`src/bot_api.h`): own position, life, mana, xp, level; monsters around the player (id, class, position, life, mode); items, skills, stats; level id and warp points; objects; collision grid; the map seed.
- **Actions** (`src/bot_actions.cpp`): run to a location, attack a unit, use an item or potion (client packets `0x03`, `0x06`, `0x20`).
- **Seed hook**: `bot_set_seed` forces the map seed of games created afterwards, so runs are reproducible. `bot_spawn_monster` is a test helper.
- **Recorder + viewer**: `recorder/` samples a run into a JSON replay (`docs/REPLAY_FORMAT.md`), `viewer/replay_viewer.html` plays it in a browser.
- **Example bot** (`examples/simple_bot.cpp`): walks from town to Blood Moor and kills one monster. Just enough to test the API.
- **Level 1 saves** (`saves/`): Amazon, Paladin, Barbarian, Druid, Assassin (Sorceress and Necromancer are not included yet).

- **Speed**: `bot_set_frame_rate` and `bot_pump_pass` let a run go about 4x to 14x faster than the game clock (`SPEED=10 scripts/run_example.sh`, see `docs/SPEED.md`).

Docs: `docs/SPEED.md` (faster than real time), `docs/API_NOTES.md` (engine sources and packet layouts, verified or guessed), `docs/GAME_RULES.md`, `docs/REPLAY_FORMAT.md`.

## You need your own game files

This repository contains no Blizzard files and no data extracted from them. Provide your own legitimate Diablo II + Lord of Destruction **1.14d** folder (the MPQ files) and point `D2_MPQ_DIR` at it.

## Build (Linux or WSL Ubuntu)

```sh
sudo apt install clang lld cmake ninja-build git python3
git clone --recursive https://github.com/<you>/d2-headless-bot-api && cd d2-headless-bot-api
scripts/build_redivivus.sh      # Redivivus pinned at 950fbe79b8ee, about 6 min, about 450 MB
scripts/build.sh                # builds build/simple_bot and build/recorder_bot
```

Nothing in the build touches your game files. You point at them only at run time (next section).

The Redivivus commit is pinned on purpose: `bot_api.cpp` reads engine structs, and later commits of Redivivus change them (the link fails or the player is never seen). Redivivus is MIT licensed, "Copyright (c) 2026 the Redivivus contributors". If you already have a build of that exact commit, set `REDIVIVUS_SRC` (and `REDIVIVUS_BUILD`) instead.

## Run (step 3: point at your own game files)

```sh
export D2_MPQ_DIR=/path/to/your/d2-1.14d   # step 3, the only place: the folder with your patched 1.14d MPQs (d2data.mpq, d2exp.mpq, patch_d2.mpq, ...)
scripts/run_example.sh Barbarian 12345       # class, map seed; exit code 0 = the monster was killed
RD_STAGE=B scripts/run_example.sh            # explore Blood Moor and kill the first natural monster
pip install mpyq && scripts/run_recorder.sh  # writes replay.json (names read from your own MPQ) and validates it
```

Then open `viewer/replay_viewer.html` in a browser and load `replay.json`. Unit test of the replay check: `python3 -m unittest discover tests`. End-to-end: `tests/smoke.sh`.

## Replay format

JSON v2: `areas[]` (name, origin, walkable grid, marks), `frames[]` every 0.5 s of game time (position, life, mana, xp, nearby monsters), `events[]` (kill, area, level, done). Coordinates are engine coordinates minus the area origin. Details in `docs/REPLAY_FORMAT.md`.

## Licenses

MIT for the code in this repository (`LICENSE`). Third-party components: see `NOTICE.md`. Not affiliated with Blizzard Entertainment.
