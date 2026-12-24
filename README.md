# d2-headless-bot-api

A small C/C++ API to write bots for a **headless Diablo II: Lord of Destruction 1.14d server** that runs in the bot's own process, on top of [Redivivus](https://github.com/jaenster/redivivus). A bot gets what a game client cannot see, exact state read from the engine, and acts only through ordinary client packets.

- **State reads** ([`src/bot_api.h`](src/bot_api.h)): own position, life, mana, experience, level and stats; monsters around the player (class, position, life, mode, champion or unique, town NPC); items and skills; level id, level points and warps; objects, shrines and portals; states, corpses, missiles, pets and players; whole level maps; monster and level names; the map seed. Every function is listed in [`docs/API.md`](docs/API.md).
- **Actions**: one function per client packet the engine handles, 84 packets in all: movement, every way to cast a skill, NPC dialogue, trade, repair, gambling, mercenaries, the cursor, the bags, the belt, equipment, the cube, the stash, waypoints, respawn, chat, party, joining and leaving. See [Actions](#actions) below and the packet reference [`docs/PACKETS.md`](docs/PACKETS.md).
- **Twelve example bots** ([`examples/scenarios/`](examples/scenarios)), one per theme, that together send every packet the API wraps and check the effect with the reads. With the other examples, they call every function of the header. See [Example bots](#example-bots).
- **Item pickup**: `bot_ground_items` lists items on the ground and `bot_pickup_item` (packet `0x16`) picks one up; `BOT_STAGE=L` drops items of every quality and picks them all up.
- **Runs**: the example bot can play several games in a row with the same character (kill monsters, leave, join a new game, repeat); see `BOT_STAGE=R` below. Monsters do not respawn inside a game, so a new game is what starts a run over.
- **Real loot run and item names**: `BOT_STAGE=K` kills monsters, picks up gold and items they drop, and stops after 2 items; items carry their name (`BotItem.name`).
- **World changes for mods and scenarios**: teleport, warp to another level of the act, spawn and remove chests and monsters, set life, mana and gold. They call the engine directly, not through packets, and each one is covered by the smoke test (`BOT_STAGE=M`).
- **Reproducible maps**: `bot_set_seed` forces the map seed of the next games.
- **Campaign bots** ([`examples/campaign/`](examples/campaign)), one per class, that play the whole of Normal difficulty, from a level 1 save to Baal. Results and known limits: [`docs/CAMPAIGN.md`](docs/CAMPAIGN.md).
- **Faster than real time**: `bot_set_frame_rate` and `bot_pump_pass` run a game several times faster than the game clock ([`docs/SPEED.md`](docs/SPEED.md)).
- **Example bot** ([`examples/simple_bot.cpp`](examples/simple_bot.cpp)): walks from town to Blood Moor and kills a monster, or drinks a potion, loots, runs several games.
- **Recorder, viewer and replay bank**: [`recorder/`](recorder) turns a run into a JSON replay ([`docs/REPLAY_FORMAT.md`](docs/REPLAY_FORMAT.md)) and [`viewer/replay_viewer.html`](viewer/replay_viewer.html) plays it in a browser, offline: a parchment map in the style of a Diablo II automap, a journal, speed control and seek bar. [`replays/`](replays) holds one ready-made replay per class (Barbarian, Necromancer, Sorceress) and three demos (runs, loot, a loot run). Their area, monster and item names and their maps come from the game, as in an online game guide: see [Replays](#replays-and-game-content).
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
scripts/build.sh             # build/simple_bot, build/recorder_bot and the example bots in build/scenarios/
scripts/test.sh              # unit tests, no game files needed
```

On WSL, clone inside the Linux file system (for example under `~/`), not under `/mnt/c`: the build is much slower there.

Redivivus is pinned to commit [`d645118fd1ad`](https://github.com/jaenster/redivivus/tree/d645118fd1ad54381406fd5ea706d9f4cba90941) on purpose: `bot_api.cpp` reads engine structs, and later Redivivus commits change them. If you already have a build of that exact commit (for example from [d2-headless-benchmark](https://github.com/vincent-heng/d2-headless-benchmark)), point `REDIVIVUS_SRC` at its source and `REDIVIVUS_BUILD` at its build folder instead of building it again. The same variables are the way out if the upstream repository ever disappears: the build works from any copy of the pinned commit.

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

Then open `viewer/replay_viewer.html` in a browser and open `replay.json` (Open file). To play the ready-made replays of [`replays/`](replays) with the Bank menu, serve the folder over HTTP first: `python3 -m http.server`, then open `http://localhost:8000/viewer/replay_viewer.html`.

While it runs, the example bot's server listens on port 4123 (`BOT_PORT`) **on every network interface** and accepts any client that knows the fixed join hash. Run it on a trusted machine or behind a firewall; see [`SECURITY.md`](SECURITY.md).

## Actions

Each action builds one client packet and hands it to the sender your program installs with `bot_set_sender` (the example programs send it on their socket to the server). It returns 1 when the packet was handed over, 0 when no sender is installed or an argument cannot be encoded. The server checks every packet and quietly ignores one it refuses (out of range, wrong cursor, not enough gold), so read the state afterwards to know what happened. Unit types are `BOT_UNIT_PLAYER` 0, `BOT_UNIT_MONSTER` 1 (NPCs too), `BOT_UNIT_OBJECT` 2, `BOT_UNIT_ITEM` 4, `BOT_UNIT_WARP` 5. Layout, engine handler and what was checked in a run: [`docs/PACKETS.md`](docs/PACKETS.md).

| Theme | Functions (packet) | Example |
| :-- | :-- | :-- |
| Join and leave | `bot_game_logon` (68), `bot_enter_game` (6B), `bot_leave_game` (69) | `bot_game_logon(hash, gameId, save[0x28], "MyChar");` |
| Movement | `bot_walk_to` (01), `bot_walk_to_unit` (02), `bot_move_to` (03, run), `bot_run_to_unit` (04), `bot_start_running` (53), `bot_stop_running` (54), `bot_sync_position` (5F), `bot_keepalive` (0B) | `bot_move_to(me.x + 10, me.y);` |
| Skills | `bot_select_skill` (3C), `bot_left_skill_at` (05), `bot_left_skill_on_unit` (06), `bot_attack_unit` (06), `..._hold` (07, 0E), `..._repeat` (08, 09, 0F, 10), `..._hold_repeat` (0A, 11), `bot_right_skill_at` (0C), `bot_right_skill_on_unit` (0D), `bot_stop_channel_skill` (12) | `bot_select_skill(36, 0, BOT_SKILL_OWNER_SELF); bot_right_skill_on_unit(BOT_UNIT_MONSTER, m.id);` |
| Points and hotkeys | `bot_stat_points` (3A), `bot_skill_point` (3B), `bot_set_hotkey` (51) | `bot_stat_points(3, 5);  /* 5 points into vitality */` |
| Units and objects | `bot_interact` (13), `bot_activate_object` (3D), `bot_request_unit_update` (4B), `bot_take_waypoint` (49), `bot_respawn` (41) | `bot_interact(BOT_UNIT_OBJECT, waypoint.id); bot_take_waypoint(waypoint.id, 3);` |
| NPC dialogue and quests | `bot_npc_open` (2F), `bot_npc_close` (30), `bot_npc_dialog` (31), `bot_npc_menu` (38), `bot_heard_welcome` (4D), `bot_move_npc` (59), `bot_request_quest_status` (40), `bot_quest_seen` (58), `bot_read_quest_item` (3E), `bot_cutscene_done` (48), `bot_staff_in_orifice` (44) | `bot_interact(1, akara); bot_npc_open(akara); bot_npc_menu(akara, 1, 0);` |
| Trade, repair, gamble | `bot_buy_item` (32), `bot_sell_item` (33), `bot_repair` (35), `bot_identify_all` (34), `bot_identify_gamble` (37) | `bot_buy_item(akara, st[i].id, 0, 0, st[i].price);` |
| Mercenary | `bot_hire_merc` (36), `bot_revive_merc` (62), `bot_merc_item` (61), `bot_merc_interact` (46), `bot_merc_move` (47), `bot_use_potion_on_merc` (26) | `bot_hire_merc(kashya, offers[0].nameId);` |
| Cursor, bags, equipment | `bot_pickup_item` (16), `bot_pickup_item_to_cursor` (16), `bot_drop_cursor_item` (17), `bot_item_to_grid` (18), `bot_item_to_cursor` (19), `bot_equip` (1A), `bot_equip_remove_opposite` (1B), `bot_unequip` (1C), `bot_swap_equipped` (1D), `bot_double_swap_equipped` (1E), `bot_swap_cursor_grid` (1F), `bot_weapon_swap` (60), `bot_drop_gold` (50) | `bot_item_to_cursor(helm); bot_equip(helm, 1);` |
| Use, belt, stacks, sockets, cube, stash | `bot_use_potion` (26), `bot_use_item_at` (20), `bot_use_item_on_item` (27), `bot_stack_items` (21), `bot_item_to_belt` (23), `bot_belt_to_cursor` (24), `bot_swap_belt_item` (25), `bot_item_to_belt_auto` (63), `bot_scroll_to_book` (29), `bot_socket_item` (28), `bot_item_to_cube` (2A), `bot_click_button` (4F), `bot_transmogrify_item` (4C) | `bot_use_item_at(tpTome, me.x, me.y);  /* open a town portal */` |
| Chat and party | `bot_chat` (15), `bot_overhead_message` (14), `bot_emote` (3F), `bot_party_toggle` (5D), `bot_party_action` (5E) | `bot_chat("hello", NULL);` |

Nine handlers of the engine have no wrapper because they do nothing in 1.14d (0x22, 0x2C, 0x2D, 0x2E, 0x39, 0x42, 0x43, 0x45, 0x52); the list with the reasons is in [`docs/PACKETS.md`](docs/PACKETS.md#packets-with-no-wrapper).

## Example bots

Twelve small programs (plus `first_bot`, the tutorial's bot) in [`examples/scenarios/`](examples/scenarios), built by `scripts/build.sh` into `build/scenarios/`. Each joins a game with a level 1 save, runs a list of steps, and checks each effect with the state reads. A check is either hard (the bot fails if it does not happen) or soft (printed as `no effect (soft)` when the game state may not allow it, for example an attack that misses). Where a level 1 character is not enough, a bot raises what it needs with `bot_set_stat`. They share a small harness ([`examples/scenario.h`](examples/scenario.h)) that you can reuse for your own bots.

| Bot | What it does | Packets |
| :-- | :-- | :-- |
| `movement` | walk and run to cells and NPCs, walk/run switch, position resync | 01 02 03 04 0B 4B 53 54 5F |
| `skills` | every left and right skill packet on spawned Fallen in Blood Moor, hotkeys, points | 05..12 3A 3B 3C 51 |
| `npc_dialog` | talk to Warriv, quest packets, move an NPC, open a chest, read a quest scroll | 13 2F 30 31 3D 3E 40 44 48 4D 58 59 |
| `trade` | buy, sell and belt fill at Akara, repair at Charsi, gamble and identify at Gheed | 32 33 34 35 37 38 |
| `merc` | hire at Kashya, orders, helm and potion for the mercenary | 26 36 46 47 61 62 |
| `inventory` | cursor, grid, body slots, two-handed swaps, weapon sets, stacks, gold | 16..1F 21 4C 50 60 |
| `belt` | potions between belt, cursor and bags, drink, tome refill, identify, town portal | 16 20 23 24 25 26 27 29 63 |
| `cube_stash` | cube transmute, stash gold and items, socketing | 18 20 28 2A 4F |
| `waypoint_respawn` | activate a waypoint and travel, die and respawn in town | 41 49 |
| `social` | chat, whisper, overhead text, emote, party packets | 14 15 3F 5D 5E |
| `senses` | states, war cries, hotkeys, weapon sets, portals, shrines, corpses, missiles, charged items | 06 0C 0D 20 3A 3B 3C 51 60 |
| `world` | names, tables, level maps and exits, warps, quests, recipes, the own corpse | 13 30 41 |

```sh
export D2_MPQ_DIR=/path/to/your/diablo2-1.14d
scripts/run_scenario.sh trade                  # one bot, Barbarian, seed 12345; exit code 0 = passed
scripts/run_scenario.sh skills Sorceress 777   # another class and map seed
SPEED=7 scripts/run_scenario.sh inventory      # faster than real time
BOT_D2S=/path/to/level12.d2s scripts/run_scenario.sh merc   # your own save
tests/scenarios.sh                             # all of them, then check that every wrapped packet was sent
```

Each run prints `[check] <what>: ok`, `FAILED` or `no effect (soft)`, then the client packets it sent and the server packets it received, by opcode.

### Campaign bots

Seven bots, one per class, that share a runtime (travel, fights, town, gear, the 23 quests of the plan) and differ by one small file with the build. Run against the real game, all seven went from level 1 to Baal on the same code (commit `b353ddb`), in 26 to 113 hours of game time; the Druid and the Necromancer had to go on from their save after an engine crash ([results and known limits](docs/CAMPAIGN.md)).

```sh
SPEED=10 BOT_UNTIL=den scripts/run_campaign.sh Paladin   # the first quest only
SPEED=max scripts/run_campaign.sh Paladin                # the whole campaign, without a frame limit; run it again to go on after a stop
```

[`docs/CAMPAIGN.md`](docs/CAMPAIGN.md) explains the options, the exit codes, the code and how to find a failure in the log.

## Writing a bot

Start with the tutorial [`docs/FIRST_BOT.md`](docs/FIRST_BOT.md): a complete bot of about forty lines on top of the example harness ([`examples/scenarios/first_bot.cpp`](examples/scenarios/first_bot.cpp)). Then read [`src/bot_api.h`](src/bot_api.h): it states the threading rule (engine reads run on the server thread, from `on_tick`) and the single return-value convention. [`examples/simple_bot.cpp`](examples/simple_bot.cpp) shows a full bot without the harness: it hosts the server, joins with a character and calls the API about twice per game frame. [`docs/API.md`](docs/API.md) lists every read and helper by theme. [`docs/ENGINE_FACTS.md`](docs/ENGINE_FACTS.md) lists the game rules a bot author needs, and [`docs/API_NOTES.md`](docs/API_NOTES.md) cites the engine source of every read, with what was verified in a run.

## Troubleshooting

- **`missing .../libredivivus_server.a`**: run `scripts/build_redivivus.sh` first, or set `REDIVIVUS_SRC` and `REDIVIVUS_BUILD` to an existing build of the pinned commit.
- **The bot cannot load the game data / crashes at start**: check `D2_MPQ_DIR` points at the folder with `d2data.mpq`, `d2exp.mpq` and `patch_d2.mpq` of version 1.14d, with lowercase names.
- **`connect: Connection refused` or `rd_server_create failed`**: another bot still holds the port. Set `BOT_PORT` to a free port (`tests/scenarios.sh` uses a new port for each bot).
- **An action returns 1 but nothing happens**: the server refused the packet. Typical causes: too far from the target (most unit packets need 10 to 50 cells), an item already on the cursor, not enough gold (a character holds at most level x 10000 gold in its bags), the NPC dialogue not opened first (`bot_interact`, then `bot_npc_open`, then `bot_npc_menu`), or a rule of the game (Kashya hires from level 8; an identify scroll needs two `bot_use_item_on_item` calls). [`docs/PACKETS.md`](docs/PACKETS.md) gives the conditions of each packet.
- **A read returns 0 or -1**: call `bot_last_error()`; `"game busy"` means the read ran outside the server thread. Do engine reads only from `on_tick`.
- **An NPC or object is not found**: the reads only see the rooms loaded around the player. Move closer (the example harness walks the town with short teleports until the target shows up).
- **Slow build on WSL**: clone under `~/`, not `/mnt/c`.

## License

MIT for the code in this repository ([`LICENSE`](LICENSE)). Third-party notices: [`NOTICE.md`](NOTICE.md). Contributing: [`CONTRIBUTING.md`](CONTRIBUTING.md). Changes: [`CHANGELOG.md`](CHANGELOG.md).
