# d2-headless-bot-api

A small C/C++ API to write bots for a **headless Diablo II: Lord of Destruction 1.14d server** that runs in the bot's own process, on top of [Redivivus](https://github.com/jaenster/redivivus). A bot gets what a game client cannot see, exact state read from the engine, and acts only through ordinary client packets.

- **State reads** ([`src/bot_api.h`](src/bot_api.h)): own position, life, mana, experience, level and stats; monsters around the player (class, position, life, mode, champion or unique, town NPC); items and skills; level id, level points and warps; objects such as town portals; the collision grid; monster and level names; the map seed.
- **Actions**: run to a location, attack a monster, drink a potion (client packets `0x03`, `0x06`, `0x26`).
- **Item pickup**: `bot_ground_items` lists items on the ground and `bot_pickup_item` (packet `0x16`) picks one up; `BOT_STAGE=L` drops items of every quality and picks them all up.
- **Runs**: the example bot can play several games in a row with the same character (kill monsters, leave, join a new game, repeat); see `BOT_STAGE=R` below. Monsters do not respawn inside a game, so a new game is what starts a run over.
- **Real loot run and item names**: `BOT_STAGE=K` kills monsters, picks up gold and items they drop, and stops after 2 items; items carry their name (`BotItem.name`).
- **World changes for mods and scenarios**: teleport, warp to another level of the act, spawn and remove chests and monsters, set life, mana and gold. They call the engine directly, not through packets, and each one is covered by the smoke test (`BOT_STAGE=M`).
- **Reproducible maps**: `bot_set_seed` forces the map seed of the next games.
- **Faster than real time**: `bot_set_frame_rate` and `bot_pump_pass` run a game several times faster than the game clock ([`docs/SPEED.md`](docs/SPEED.md)).
- **Example bot** ([`examples/simple_bot.cpp`](examples/simple_bot.cpp)): walks from town to Blood Moor and kills a monster, or drinks a potion. It is just enough to exercise the API.
- **Recorder, viewer and replay bank**: [`recorder/`](recorder) turns a run into a JSON replay ([`docs/REPLAY_FORMAT.md`](docs/REPLAY_FORMAT.md)) and [`viewer/replay_viewer.html`](viewer/replay_viewer.html) plays it in a browser, offline, with Pause, Restart and a speed control. [`replays/`](replays) holds one ready-made replay per class (Barbarian, Necromancer, Sorceress) and three demos (runs, loot, a loot run). Their area, monster and item names and their maps come from the game, as in an online game guide: see [Replays](#replays-and-game-content).
- **Level 1 saves** ([`saves/`](saves)): all seven classes (Amazon, Sorceress, Necromancer, Paladin, Barbarian, Druid and Assassin).

The header can be used from C, C++ or any language with a C foreign function interface. All documentation is listed in [`docs/README.md`](docs/README.md).

## Replays and game content

The replays in [`replays/`](replays) were recorded from a game on a private server. They show names (areas such as Blood Moor, monsters, items) and a map of each area visited, taken from the game's data at run time, the way an online guide shows maps and item names. The project is unofficial and not affiliated with or endorsed by Blizzard Entertainment, and nothing is sold. The game files themselves (MPQ archives, data tables, sprites, sounds) are not in the repository and never will be. If you prefer replays without game names or maps, `BOT_REC_SCHEMATIC=1` or `scripts/record_bank.sh --schematic` writes them (docs/REPLAY_FORMAT.md). If a rights holder asks for these replays to be removed, they will be.

## Legal notice

- **Bring your own game.** This repository contains no Blizzard program files and no game data files (MPQ archives, data tables, sprites). You need your own legitimate copy of Diablo II and Lord of Destruction, patched to 1.14d.
- **Redivivus is a decompilation.** Redivivus describes itself as the shipped `Game.exe` recovered as C++ source. Its MIT license is a grant from the Redivivus authors; it cannot grant any right in Blizzard's own code. This repository only references Redivivus as a git submodule and contains none of its code.
- **Do not distribute built binaries.** Programs built from this repository link that decompilation. Build them yourself, for your own use.
- **Offline research only.** The server runs on your own machine, with your own characters. Never use this project on Battle.net, or on any server or service whose terms forbid automation.

Diablo II and Lord of Destruction are trademarks of Blizzard Entertainment. This project is not affiliated with or endorsed by Blizzard. Third-party components are listed in [`NOTICE.md`](NOTICE.md). This notice is not legal advice.

## Build

Tested from a fresh clone on Ubuntu 26.04 (clang 21.1.8, CMake 4.2.3, Ninja 1.13.2) and Ubuntu 24.04 (clang 18.1.3, CMake 3.28.3, Ninja 1.11.1), both under WSL 2, with the packages below. CMake 3.20 or later is required.

```sh
sudo apt install clang lld cmake ninja-build git python3
git clone --recursive --shallow-submodules https://github.com/vincent-heng/d2-headless-bot-api
cd d2-headless-bot-api
scripts/build_redivivus.sh   # pinned Redivivus server library into build/redivivus: 2 to 6 minutes, about 450 MB
scripts/build.sh             # build/simple_bot and build/recorder_bot
scripts/test.sh              # unit tests, no game files needed
```

On WSL, clone inside the Linux file system (for example under `~/`), not under `/mnt/c`: the build is much slower there.

Redivivus is pinned to commit [`950fbe79b8ee`](https://github.com/jaenster/redivivus/tree/950fbe79b8ee10aa04290e4350037ca3a936b389) on purpose: `bot_api.cpp` reads engine structs, and later Redivivus commits change them. If you already have a build of that exact commit (for example from [d2-headless-benchmark](https://github.com/vincent-heng/d2-headless-benchmark)), point `REDIVIVUS_SRC` at its source and `REDIVIVUS_BUILD` at its build folder instead of building it again. The same variables are the way out if the upstream repository ever disappears: the build works from any copy of the pinned commit.

Nothing in the build reads your game files. They are only needed at run time.

## Run

Point `D2_MPQ_DIR` at the folder that holds your 1.14d MPQ files (`d2data.mpq`, `d2exp.mpq`, `patch_d2.mpq`, ...). Linux file names are case sensitive: keep them lowercase.

```sh
export D2_MPQ_DIR=/path/to/your/diablo2-1.14d
scripts/run_example.sh Barbarian 12345        # class and map seed; exit code 0 = the monster was killed
BOT_STAGE=B scripts/run_example.sh            # explore Blood Moor and kill the first natural monster
BOT_STAGE=P scripts/run_example.sh Amazon     # drink a belt potion and check that it was consumed
SPEED=10 scripts/run_example.sh Paladin 777   # about 10 times faster than real time
scripts/run_recorder.sh replay.json           # record a run and validate the replay (a third argument picks the class)
BOT_STAGE=M scripts/run_example.sh Sorceress  # try the world-changing calls: teleport, warp, chests, monsters, vitals, gold
BOT_STAGE=R SPEED=10 RUN_TIMEOUT=900 scripts/run_example.sh Barbarian  # two games: 10 kills, leave, join a new game with the same character, 10 kills
BOT_STAGE=K SPEED=10 RUN_TIMEOUT=900 scripts/run_example.sh Barbarian  # kill monsters, pick up their gold and 2 items
BOT_STAGE=L scripts/run_example.sh Sorceress  # drop items of every quality, pick them up for real, check them in the bags
scripts/record_bank.sh                        # re-record replays/: the three classes, the loot and runs demos
scripts/record_bank.sh --schematic            # the same, without game names or maps, into replays/schematic/
tests/smoke.sh                                # all of the above as one end-to-end test
```

Then open `viewer/replay_viewer.html` in a browser and load `replay.json`. To play the ready-made replays of [`replays/`](replays) with the Bank menu, serve the folder over HTTP first: `python3 -m http.server`, then open `http://localhost:8000/viewer/replay_viewer.html`.

While it runs, the example bot's server listens on port 4123 (`BOT_PORT`) **on every network interface** and accepts any client that knows the fixed join hash. Run it on a trusted machine or behind a firewall; see [`SECURITY.md`](SECURITY.md).

## Writing a bot

Read [`src/bot_api.h`](src/bot_api.h) first: it states the threading rule (engine reads run on the server thread, from `on_tick`) and the single return-value convention. Then follow [`examples/simple_bot.cpp`](examples/simple_bot.cpp), which hosts the server, joins with a character and calls the API about twice per game frame. [`docs/ENGINE_FACTS.md`](docs/ENGINE_FACTS.md) lists the game rules a bot author needs, and [`docs/API_NOTES.md`](docs/API_NOTES.md) cites the engine source of every read and packet, with what was verified in a run.

## License

MIT for the code in this repository ([`LICENSE`](LICENSE)). Third-party notices: [`NOTICE.md`](NOTICE.md). Contributing: [`CONTRIBUTING.md`](CONTRIBUTING.md). Changes: [`CHANGELOG.md`](CHANGELOG.md).
